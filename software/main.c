#include "config.h"
#include "game.h"
#include "scoreboard.h"
#include "serial.h"
#include "ui.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#define HANDSHAKE_TIMEOUT_MS  1000
#define POLL_TIMEOUT_MS       250

/*
 * Jelzéskezelő által állított leállási flag.
 * volatile sig_atomic_t biztosítja, hogy a jelzéskezelő és a főciklus
 * közötti írás/olvasás megszakításbiztos legyen.
 */
static volatile sig_atomic_t gStopRequested = 0;

/* Alkalmazás teljes futási kontextusa */
typedef struct {
    AppConfig_t     cfg;
    SerialConn_t    serial;
    GameState_t     state;
    ScoreBoard_t    sb;
    UiView_t        view;
    SettingsDraft_t draft;
    bool            scoreSaved;
    bool            dirty; /* true esetén újra kell rajzolni a képernyőt */
    char            statusMsg[MAX_STATUS_LEN];
} AppContext_t;

/*
 * Aszinkron jelzéskezelő (SIGINT, SIGTERM).
 * Szándékosan CSAK egy flaget állít (nem hív printf-et vagy más nem
 * async-signal-safe függvényt), a tiszta leállást a főciklus végzi.
 */
static void handle_stop_signal(int signum)
{
    (void)signum;
    gStopRequested = 1;
}

/* SIGINT, SIGTERM regisztrálása sigaction()-nel, valamint SIGPIPE figyelmen kívül hagyása */
static bool setup_signals(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_stop_signal;
    sigemptyset(&sa.sa_mask);
    /*
     * sa_flags = 0 (nincs SA_RESTART): így Ctrl+C esetén a blokkoló poll()
     * azonnal visszatér EINTR-rel, és a program késlekedés nélkül leáll.
     */
    sa.sa_flags = 0;

    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction(SIGINT) failed");
        return false;
    }
    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        perror("sigaction(SIGTERM) failed");
        return false;
    }

    /* Ha írás közben szakadna meg a port, ne ölje meg SIGPIPE a folyamatot */
    struct sigaction saIgn;
    memset(&saIgn, 0, sizeof(saIgn));
    saIgn.sa_handler = SIG_IGN;
    sigemptyset(&saIgn.sa_mask);
    sigaction(SIGPIPE, &saIgn, NULL);

    return true;
}

/* Formázott státuszüzenet beállítása a képernyő aljára */
static void set_status(AppContext_t *app, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vsnprintf(app->statusMsg, sizeof(app->statusMsg), fmt, args);
    va_end(args);
    app->dirty = true;
}

/* Beállítások nézet előkészítése az aktuális MCU állapot és név alapján */
static void enter_settings_view(AppContext_t *app)
{
    app->draft.selectedRow = 0U;
    app->draft.difficulty  = app->state.valid ? (uint8_t)app->state.difficulty : DIFF_MEDIUM;
    app->draft.maxDucks    = app->state.valid ? app->state.maxDucks : DEFAULT_MAX_DUCKS;
    snprintf(app->draft.userName, sizeof(app->draft.userName), "%s", app->cfg.userName);

    app->view = UI_VIEW_SETTINGS;
    set_status(app, "Adjust parameters and press [Enter] to send to board.");
}

/* Aktuális nézet kirajzolása */
static void render_current_view(const AppContext_t *app)
{
    switch (app->view) {
        case UI_VIEW_MENU:
            UI_RenderMenu(&app->cfg, &app->state, app->statusMsg);
            break;

        case UI_VIEW_SETTINGS:
            UI_RenderSettings(&app->draft, app->statusMsg);
            break;

        case UI_VIEW_SCOREBOARD:
            UI_RenderScoreboard(&app->sb, app->cfg.scoreFile);
            break;

        case UI_VIEW_GAME:
            UI_RenderGame(&app->cfg, &app->state, app->statusMsg);
            break;

        case UI_VIEW_ENDGAME:
            UI_RenderEndGame(&app->cfg, &app->state, app->scoreSaved, app->statusMsg);
            break;
    }
}

/* Soros portról érkező esemény (U / OK / ERR) feldolgozása */
static void process_serial_event(AppContext_t *app, const SerialEvent_t *ev)
{
    switch (ev->type) {
        case SERIAL_EV_UPDATE: {
            bool hadValid      = app->state.valid;
            MenuState_t oldMnu = app->state.menuState;

            app->state = ev->state;
            app->dirty = true;

            /*
             * Kör vége detektálása (PROTOCOL.md 5. fejezet):
             * pontosan a MENU_INGAME (2) -> MENU_ENDGAME (3) átmenetkor mentjük
             * el az eredményt a szövegfájlba, így egy kör biztosan csak egyszer mentődik.
             */
            if (hadValid &&
                oldMnu == MENU_INGAME &&
                app->state.menuState == MENU_ENDGAME) {

                bool saved = ScoreBoard_Append(&app->sb,
                                               app->cfg.scoreFile,
                                               app->cfg.userName,
                                               (uint8_t)app->state.difficulty,
                                               app->state.ducksShot,
                                               app->state.maxDucks);
                if (saved) {
                    ScoreBoard_Sort(&app->sb);
                    app->scoreSaved = true;
                    app->statusMsg[0] = '\0';
                    syslog(LOG_INFO, "Round saved: player=%s diff=%u score=%u/%u",
                           app->cfg.userName,
                           (unsigned int)app->state.difficulty,
                           (unsigned int)app->state.ducksShot,
                           (unsigned int)app->state.maxDucks);
                } else {
                    app->scoreSaved = false;
                    set_status(app, "Warning: failed to write score to '%s'.", app->cfg.scoreFile);
                    syslog(LOG_ERR, "Failed to save score to '%s'.", app->cfg.scoreFile);
                }
            }

            /* Linux UI nézet automatikus szinkronizálása az MCU állapotával */
            if (app->state.menuState == MENU_INGAME) {
                if (app->view != UI_VIEW_GAME) {
                    app->view = UI_VIEW_GAME;
                    app->scoreSaved = false;
                    app->statusMsg[0] = '\0';
                }
            } else if (app->state.menuState == MENU_ENDGAME) {
                /* Csak akkor ugrunk ENDGAME nézetre, ha nem a toplistát nézi épp a játékos */
                if (app->view != UI_VIEW_SCOREBOARD) {
                    app->view = UI_VIEW_ENDGAME;
                }
            } else {
                /* MENU_WELCOME vagy MENU_SETDIFF: ha játékban/endgame-ben voltunk, vissza menübe */
                if (app->view == UI_VIEW_GAME || app->view == UI_VIEW_ENDGAME) {
                    app->view = UI_VIEW_MENU;
                }
            }
            break;
        }

        case SERIAL_EV_OK:
            syslog(LOG_DEBUG, "MCU acknowledged command '%c'.", ev->okCmd);
            if (ev->okCmd == 'C') {
                set_status(app, "Configuration applied on STK3700.");
            } else if (ev->okCmd == 'M') {
                set_status(app, "Returned to board menu.");
            }
            break;

        case SERIAL_EV_ERR:
            syslog(LOG_WARNING, "MCU returned error: %s", ev->errCode);
            set_status(app, "Board error: %s", ev->errCode);
            break;
    }
}

/* Billentyűesemény kezelése az aktuális nézet szerint (false = kilépés) */
static bool process_key_input(AppContext_t *app, UiInput_t in)
{
    if (in.key == KEY_NONE) {
        return true;
    }
    if (in.key == KEY_EOF) {
        return false;
    }

    switch (app->view) {
        /* ---------- FŐMENÜ ---------- */
        case UI_VIEW_MENU:
            if (in.key == KEY_ENTER || (in.key == KEY_CHAR && (in.ch == 's' || in.ch == 'S'))) {
                if (!Serial_SendSimple(&app->serial, 'S')) {
                    set_status(app, "Failed to send Start command.");
                } else if (app->state.valid && app->state.menuState == MENU_WELCOME) {
                    set_status(app, "Board exited welcome screen. Press [S] again to start!");
                } else {
                    set_status(app, "Starting round...");
                }
            } else if (in.key == KEY_CHAR && (in.ch == 'c' || in.ch == 'C')) {
                if (app->state.valid && app->state.menuState == MENU_INGAME) {
                    set_status(app, "Cannot open settings while a game is in progress.");
                } else {
                    enter_settings_view(app);
                }
            } else if (in.key == KEY_CHAR && (in.ch == 't' || in.ch == 'T')) {
                ScoreBoard_Sort(&app->sb);
                app->view  = UI_VIEW_SCOREBOARD;
                app->dirty = true;
            } else if (in.key == KEY_LEFT) {
                Serial_SendSimple(&app->serial, 'L');
            } else if (in.key == KEY_RIGHT) {
                Serial_SendSimple(&app->serial, 'R');
            } else if (in.key == KEY_CHAR && (in.ch == 'q' || in.ch == 'Q')) {
                return false;
            }
            break;

        /* ---------- BEÁLLÍTÁSOK MENÜ ---------- */
        case UI_VIEW_SETTINGS:
            if (in.key == KEY_UP) {
                app->draft.selectedRow = (app->draft.selectedRow == 0U) ? 2U : (app->draft.selectedRow - 1U);
                app->dirty = true;
            } else if (in.key == KEY_DOWN) {
                app->draft.selectedRow = (app->draft.selectedRow + 1U) % 3U;
                app->dirty = true;
            } else if (in.key == KEY_LEFT) {
                if (app->draft.selectedRow == 0U && app->draft.difficulty > GAME_DIFF_MIN) {
                    app->draft.difficulty--;
                    app->dirty = true;
                } else if (app->draft.selectedRow == 1U && app->draft.maxDucks > GAME_DUCKS_MIN) {
                    app->draft.maxDucks--;
                    app->dirty = true;
                }
            } else if (in.key == KEY_RIGHT) {
                if (app->draft.selectedRow == 0U && app->draft.difficulty < GAME_DIFF_MAX) {
                    app->draft.difficulty++;
                    app->dirty = true;
                } else if (app->draft.selectedRow == 1U && app->draft.maxDucks < GAME_DUCKS_MAX) {
                    app->draft.maxDucks++;
                    app->dirty = true;
                }
            } else if (app->draft.selectedRow == 2U && in.key == KEY_BACKSPACE) {
                size_t len = strlen(app->draft.userName);
                if (len > 0U) {
                    app->draft.userName[len - 1U] = '\0';
                    app->dirty = true;
                }
            } else if (app->draft.selectedRow == 2U && (in.key == KEY_CHAR || in.key == KEY_SPACE)) {
                char addCh = (in.key == KEY_SPACE) ? ' ' : in.ch;
                /* A pontosvesszőt tiltjuk, mert a scores.txt elválasztója */
                if (addCh != ';') {
                    size_t len = strlen(app->draft.userName);
                    if (len < (sizeof(app->draft.userName) - 1U)) {
                        app->draft.userName[len]      = addCh;
                        app->draft.userName[len + 1U] = '\0';
                        app->dirty = true;
                    }
                }
            } else if (in.key == KEY_ENTER) {
                if (app->draft.userName[0] == '\0') {
                    set_status(app, "Player name cannot be empty.");
                } else {
                    snprintf(app->cfg.userName, sizeof(app->cfg.userName), "%s", app->draft.userName);
                    if (Serial_SendConfig(&app->serial, app->draft.difficulty, app->draft.maxDucks)) {
                        app->view = UI_VIEW_MENU;
                        set_status(app, "Sent config: %s, %u ducks.",
                                   difficulty_to_str(app->draft.difficulty),
                                   (unsigned int)app->draft.maxDucks);
                    } else {
                        set_status(app, "Failed to send configuration to board.");
                    }
                }
            } else if (in.key == KEY_ESC) {
                app->view = UI_VIEW_MENU;
                set_status(app, "Settings unchanged.");
            }
            break;

        /* ---------- EREDMÉNYTÁBLA ---------- */
        case UI_VIEW_SCOREBOARD:
            if (in.key == KEY_ESC || in.key == KEY_ENTER ||
                (in.key == KEY_CHAR && (in.ch == 'b' || in.ch == 'B'))) {
                app->view  = (app->state.valid && app->state.menuState == MENU_ENDGAME)
                             ? UI_VIEW_ENDGAME
                             : UI_VIEW_MENU;
                app->dirty = true;
            } else if (in.key == KEY_CHAR && (in.ch == 'q' || in.ch == 'Q')) {
                return false;
            }
            break;

        /* ---------- JÁTÉK KÖZBEN ---------- */
        case UI_VIEW_GAME:
            if (in.key == KEY_LEFT || (in.key == KEY_CHAR && (in.ch == 'a' || in.ch == 'A'))) {
                Serial_SendSimple(&app->serial, 'L');
            } else if (in.key == KEY_RIGHT || (in.key == KEY_CHAR && (in.ch == 'd' || in.ch == 'D'))) {
                Serial_SendSimple(&app->serial, 'R');
            } else if (in.key == KEY_SPACE || (in.key == KEY_CHAR && (in.ch == 'f' || in.ch == 'F'))) {
                Serial_SendSimple(&app->serial, 'F');
            } else if (in.key == KEY_CHAR && in.ch >= '1' && in.ch <= '7') {
                Serial_SendPos(&app->serial, (uint8_t)(in.ch - '1'));
            } else if (in.key == KEY_ESC || (in.key == KEY_CHAR && (in.ch == 'm' || in.ch == 'M'))) {
                Serial_SendSimple(&app->serial, 'M');
            } else if (in.key == KEY_CHAR && (in.ch == 'q' || in.ch == 'Q')) {
                return false;
            }
            break;

        /* ---------- KÖR VÉGE ---------- */
        case UI_VIEW_ENDGAME:
            if (in.key == KEY_ENTER ||
                (in.key == KEY_CHAR && (in.ch == 's' || in.ch == 'S' || in.ch == 'm' || in.ch == 'M'))) {
                Serial_SendSimple(&app->serial, 'S');
            } else if (in.key == KEY_CHAR && (in.ch == 't' || in.ch == 'T')) {
                ScoreBoard_Sort(&app->sb);
                app->view  = UI_VIEW_SCOREBOARD;
                app->dirty = true;
            } else if (in.key == KEY_CHAR && (in.ch == 'q' || in.ch == 'Q')) {
                return false;
            }
            break;
    }

    return true;
}

int main(int argc, char *argv[])
{
    AppContext_t app;
    memset(&app, 0, sizeof(app));
    app.serial.fd = -1;
    app.view      = UI_VIEW_MENU;
    app.dirty     = true;

    /* 1. Parancssori kapcsolók feldolgozása */
    ConfigResult_t cfgRes = Config_ParseArgs(argc, argv, &app.cfg);
    if (cfgRes == CONFIG_HELP) {
        return EXIT_SUCCESS;
    }
    if (cfgRes == CONFIG_ERR) {
        return EXIT_FAILURE;
    }

    /* 2. Rendszernapló (syslog) és jelzéskezelők beállítása */
    openlog("duck_hunt", LOG_PID, LOG_USER);
    syslog(LOG_INFO, "Starting client (dev=%s, baud=%u, user=%s).",
           app.cfg.serialDev, app.cfg.baudRate, app.cfg.userName);

    if (!setup_signals()) {
        closelog();
        return EXIT_FAILURE;
    }

    /* 3. Eredménytábla betöltése szövegfájlból */
    ScoreBoard_Init(&app.sb);
    if (!ScoreBoard_Load(&app.sb, app.cfg.scoreFile)) {
        fprintf(stderr, "Error: failed to read scoreboard file '%s'.\n", app.cfg.scoreFile);
        ScoreBoard_Free(&app.sb);
        closelog();
        return EXIT_FAILURE;
    }
    ScoreBoard_Sort(&app.sb);

    /* 4. Soros port megnyitása és indulási szinkronizáció ('Q' -> 'U') */
    printf("Connecting to %s at %u bps...\n", app.cfg.serialDev, app.cfg.baudRate);
    if (!Serial_Open(&app.serial, app.cfg.serialDev, app.cfg.baudRate)) {
        ScoreBoard_Free(&app.sb);
        closelog();
        return EXIT_FAILURE;
    }

    if (!Serial_Handshake(&app.serial, &app.state, HANDSHAKE_TIMEOUT_MS)) {
        fprintf(stderr,
                "Error: no valid response from STK3700 on '%s' within %d ms.\n"
                "Check cable connection, baud rate (%u), and board firmware.\n",
                app.cfg.serialDev, HANDSHAKE_TIMEOUT_MS, app.cfg.baudRate);
        syslog(LOG_ERR, "Handshake timed out on '%s'.", app.cfg.serialDev);
        Serial_Close(&app.serial);
        ScoreBoard_Free(&app.sb);
        closelog();
        return EXIT_FAILURE;
    }

    syslog(LOG_INFO, "Handshake OK (menu=%d, diff=%d, maxDucks=%u).",
           (int)app.state.menuState,
           (int)app.state.difficulty,
           (unsigned int)app.state.maxDucks);

    /* Ha a kártya épp játékban van csatlakozáskor, egyből a játéknézetet nyitjuk meg */
    if (app.state.menuState == MENU_INGAME) {
        app.view = UI_VIEW_GAME;
    } else if (app.state.menuState == MENU_ENDGAME) {
        app.view = UI_VIEW_ENDGAME;
    }

    /* 5. Opcionális induláskori parancssori konfiguráció (-n / -m) elküldése */
    if (app.cfg.hasDifficulty || app.cfg.hasMaxDucks) {
        if (app.state.menuState == MENU_INGAME) {
            set_status(&app, "Board is mid-round; CLI config (-n/-m) skipped.");
        } else {
            uint8_t targetDiff  = app.cfg.hasDifficulty ? app.cfg.difficulty : (uint8_t)app.state.difficulty;
            uint8_t targetDucks = app.cfg.hasMaxDucks   ? app.cfg.maxDucks   : app.state.maxDucks;
            if (Serial_SendConfig(&app.serial, targetDiff, targetDucks)) {
                set_status(&app, "Applied CLI config: %s, %u ducks.",
                           difficulty_to_str(targetDiff), (unsigned int)targetDucks);
            } else {
                set_status(&app, "Warning: failed to send CLI config.");
            }
        }
    }

    /* 6. Terminál átkapcsolása raw módba */
    if (!UI_Init()) {
        Serial_Close(&app.serial);
        ScoreBoard_Free(&app.sb);
        closelog();
        return EXIT_FAILURE;
    }

    /* 7. Fő eseményhurok: poll() egyszerre figyeli az STDIN-t és a soros portot */
    struct pollfd pfds[2] = {
        [0] = { .fd = STDIN_FILENO,  .events = POLLIN },
        [1] = { .fd = app.serial.fd, .events = POLLIN }
    };

    bool running    = true;
    bool serialLost = false;

    while (running && !gStopRequested) {
        if (app.dirty) {
            render_current_view(&app);
            app.dirty = false;
        }

        int ret = poll(pfds, 2, POLL_TIMEOUT_MS);
        if (ret < 0) {
            if (errno == EINTR) {
                continue; /* Jelzés (pl. SIGINT) érkezett -> ciklusfeltétel kiléptet */
            }
            syslog(LOG_ERR, "poll() failed: %s", strerror(errno));
            break;
        }
        if (ret == 0) {
            continue; /* Timeout: nincs esemény, visszatérünk várakozni */
        }

        /* 7/A. Soros port hiba vagy kapcsolat megszakadása (pl. USB kihúzás) */
        if (pfds[1].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            serialLost = true;
            syslog(LOG_ERR, "Serial connection lost (revents=0x%x).", pfds[1].revents);
            break;
        }

        /* 7/B. Soros portról érkező adatok kiolvasása és feldolgozása */
        if (pfds[1].revents & POLLIN) {
            SerialEvent_t ev;
            int evRes;
            while ((evRes = Serial_NextEvent(&app.serial, &ev)) > 0) {
                process_serial_event(&app, &ev);
            }
            if (evRes < 0) {
                serialLost = true;
                syslog(LOG_ERR, "Serial read error / EOF.");
                break;
            }
        }

        /* 7/C. Felhasználói billentyűzet-bemenet feldolgozása */
        if (pfds[0].revents & POLLIN) {
            UiInput_t in;
            while ((in = UI_ReadKey()).key != KEY_NONE) {
                if (!process_key_input(&app, in)) {
                    running = false;
                    break;
                }
            }
        }

        if (pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            break;
        }
    }

    /* 8. Rendezett takarítás (előbb terminál visszaállítása, aztán kiírás!) */
    UI_Cleanup();
    Serial_Close(&app.serial);
    ScoreBoard_Free(&app.sb);

    if (serialLost) {
        fprintf(stderr, "Connection to STK3700 on '%s' was lost. Exiting.\n", app.cfg.serialDev);
        syslog(LOG_INFO, "Terminated due to serial disconnect.");
        closelog();
        return EXIT_FAILURE;
    }

    if (gStopRequested) {
        printf("Interrupted by signal. Goodbye!\n");
    } else {
        printf("Goodbye!\n");
    }

    syslog(LOG_INFO, "Client exited cleanly.");
    closelog();
    return EXIT_SUCCESS;
}