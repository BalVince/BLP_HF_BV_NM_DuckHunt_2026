#include "ui.h"

#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

/* ANSI színező és képernyővezérlő szekvenciák */
#define ANSI_RESET      "\033[0m"
#define ANSI_BOLD       "\033[1m"
#define ANSI_DIM        "\033[2m"
#define ANSI_RED        "\033[31m"
#define ANSI_GREEN      "\033[32m"
#define ANSI_YELLOW     "\033[33m"
#define ANSI_CYAN       "\033[36m"

#define ANSI_CLEAR_HOME "\033[H\033[2J"
#define ANSI_ALT_ON     "\033[?1049h"
#define ANSI_ALT_OFF    "\033[?1049l"
#define ANSI_CUR_HIDE   "\033[?25l"
#define ANSI_CUR_SHOW   "\033[?25h"

/* Eredeti terminálbeállítások megőrzése tiszta kilépéshez */
static struct termios origTermios;
static bool termRawActive = false;

/* Segédfüggvény: MCU menüállapot szöveges megnevezése */
static const char *menu_state_to_str(MenuState_t ms)
{
    switch (ms) {
        case MENU_WELCOME: return "WELCOME";
        case MENU_SETDIFF: return "READY (SETDIFF)";
        case MENU_INGAME:  return "IN-GAME";
        case MENU_ENDGAME: return "ROUND OVER";
        default:           return "UNKNOWN";
    }
}

/* Segédfüggvény: várakozás a következő bájtra rövid időkorláttal (ESC szekvenciákhoz) */
static bool read_byte_timeout(char *outCh, int timeoutMs)
{
    struct pollfd pfd = {
        .fd     = STDIN_FILENO,
        .events = POLLIN
    };

    int ret = poll(&pfd, 1, timeoutMs);
    if (ret <= 0 || !(pfd.revents & POLLIN)) {
        return false;
    }

    ssize_t n = read(STDIN_FILENO, outCh, 1);
    return (n == 1);
}

/* Képernyő törlése és kurzor bal felső sarokba mozgatása */
static void clear_screen(void)
{
    fputs(ANSI_CLEAR_HOME, stdout);
}

/* Állapotüzenet sor kiírása (ha van üzenet) */
static void print_status_line(const char *statusMsg)
{
    if (statusMsg != NULL && statusMsg[0] != '\0') {
        printf("\n  " ANSI_YELLOW "Status: %s" ANSI_RESET "\n", statusMsg);
    } else {
        printf("\n");
    }
}

bool UI_Init(void)
{
    if (!isatty(STDIN_FILENO)) {
        fprintf(stderr, "Error: standard input is not an interactive terminal.\n");
        return false;
    }

    if (tcgetattr(STDIN_FILENO, &origTermios) == -1) {
        perror("tcgetattr failed");
        return false;
    }

    struct termios raw = origTermios;

    /*
     * - ICANON kikapcsolása: karakterenkénti olvasás Enter lenyomása nélkül
     * - ECHO kikapcsolása: a lenyomott billentyűk ne rondítsák össze a pályát
     * - IEXTEN kikapcsolása: speciális terminál-bővítések tiltása
     * FONTOS: az ISIG bitet BEKAPCSOLVA hagyjuk, hogy a Ctrl+C továbbra is
     * SIGINT jelzést generáljon (sigaction kezelőhöz)!
     */
    raw.c_lflag &= (tcflag_t)~(ICANON | ECHO | IEXTEN);

    /* Szoftveres flow control (Ctrl+S/Ctrl+Q) és CR->NL átalakítás kikapcsolása */
    raw.c_iflag &= (tcflag_t)~(IXON | ICRNL | BRKINT | INPCK | ISTRIP);

    /* Nem-blokkoló olvasás a poll() hurokkal való együttműködéshez */
    raw.c_cc[VMIN]  = 0;
    raw.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) {
        perror("tcsetattr failed");
        return false;
    }

    termRawActive = true;

    /* Alternatív képernyőpuffer bekapcsolása és kurzor elrejtése */
    fputs(ANSI_ALT_ON ANSI_CUR_HIDE ANSI_CLEAR_HOME, stdout);
    fflush(stdout);
    return true;
}

void UI_Cleanup(void)
{
    if (termRawActive) {
        /* Kurzor és eredeti termináltartalom visszaállítása */
        fputs(ANSI_RESET ANSI_CUR_SHOW ANSI_ALT_OFF, stdout);
        fflush(stdout);

        tcsetattr(STDIN_FILENO, TCSANOW, &origTermios);
        termRawActive = false;
    }
}

UiInput_t UI_ReadKey(void)
{
    UiInput_t res = { .key = KEY_NONE, .ch = '\0' };
    char ch = '\0';

    ssize_t n = read(STDIN_FILENO, &ch, 1);
    if (n <= 0) {
        /*
         * UI_Init()-ben VMIN = 0, VTIME = 0 van beállítva (O_NONBLOCK nélkül),
         * ezért n == 0 azt jelenti, hogy elfogytak a bájtok a pufferből.
         * A terminál bezárását a main.c poll() ciklusa POLLHUP-pal detektálja.
         */
        return res; /* KEY_NONE */
    }

    /* Escape vagy ANSI nyíl-szekvencia (pl. ESC [ C = jobbra nyíl) */
    if (ch == '\033') {
        char seq0 = '\0';
        char seq1 = '\0';

        if (!read_byte_timeout(&seq0, 25)) {
            res.key = KEY_ESC;
            return res;
        }

        if ((seq0 == '[' || seq0 == 'O') && read_byte_timeout(&seq1, 25)) {
            switch (seq1) {
                case 'A': res.key = KEY_UP;    return res;
                case 'B': res.key = KEY_DOWN;  return res;
                case 'C': res.key = KEY_RIGHT; return res;
                case 'D': res.key = KEY_LEFT;  return res;
                default:  return res; /* Ismeretlen szekvencia eldobása */
            }
        }
        return res;
    }

    if (ch == '\r' || ch == '\n') {
        res.key = KEY_ENTER;
        return res;
    }
    if (ch == 0x7F || ch == '\b') {
        res.key = KEY_BACKSPACE;
        return res;
    }
    if (ch == ' ') {
        res.key = KEY_SPACE;
        return res;
    }
    if (isprint((unsigned char)ch)) {
        res.key = KEY_CHAR;
        res.ch  = ch;
    }

    return res;
}

void UI_RenderMenu(const AppConfig_t *cfg,
                   const GameState_t *state,
                   const char *statusMsg)
{
    clear_screen();

    printf(ANSI_CYAN ANSI_BOLD
           "===========================================================\n"
           "             DUCK HUNT - STK3700 LINUX CLIENT              \n"
           "===========================================================\n"
           ANSI_RESET "\n");

    printf("  Device     : %s (%u bps)\n", cfg->serialDev, cfg->baudRate);
    printf("  Player     : " ANSI_BOLD "%s" ANSI_RESET "\n", cfg->userName);
    printf("  MCU State  : " ANSI_GREEN "%s" ANSI_RESET "\n",
           state->valid ? menu_state_to_str(state->menuState) : "SYNCING...");

    if (state->valid) {
        printf("  Difficulty : " ANSI_YELLOW "%s (%u)" ANSI_RESET "\n",
               difficulty_to_str(state->difficulty),
               (unsigned int)state->difficulty);
        printf("  Max Ducks  : %u\n", (unsigned int)state->maxDucks);
    }

    printf("\n"
           "  ---------------------------------------------------------\n"
           "  [S] / [Enter]  Start Game\n"
           "  [C]            Configure Game Settings\n"
           "  [T]            View Scoreboard & Statistics\n"
           "  [<- / ->]      Quick-change Difficulty on Board\n"
           "  [Q]            Quit\n"
           "  ---------------------------------------------------------\n");

    printf(ANSI_DIM "  Tip: You can also start and control the game directly on the STK3700.\n" ANSI_RESET);
    print_status_line(statusMsg);
    fflush(stdout);
}

void UI_RenderSettings(const SettingsDraft_t *draft, const char *statusMsg)
{
    clear_screen();

    printf(ANSI_CYAN ANSI_BOLD
           "===========================================================\n"
           "                       GAME SETTINGS                       \n"
           "===========================================================\n"
           ANSI_RESET "\n");

    /* 0. sor: Nehézségi szint */
    printf("  %s Difficulty  : < %s (%u) >%s\n",
           (draft->selectedRow == 0U) ? ANSI_GREEN ANSI_BOLD ">" : " ",
           difficulty_to_str(draft->difficulty),
           (unsigned int)draft->difficulty,
           (draft->selectedRow == 0U) ? ANSI_RESET : "");

    /* 1. sor: Kacsák maximális száma */
    printf("  %s Max Ducks   : < %2u >%s\n",
           (draft->selectedRow == 1U) ? ANSI_GREEN ANSI_BOLD ">" : " ",
           (unsigned int)draft->maxDucks,
           (draft->selectedRow == 1U) ? ANSI_RESET : "");

    /* 2. sor: Játékosnév (helyi Linux beállítás a toplistához) */
    printf("  %s Player Name : [%s%s]%s\n",
           (draft->selectedRow == 2U) ? ANSI_GREEN ANSI_BOLD ">" : " ",
           draft->userName,
           (draft->selectedRow == 2U) ? "_" : "",
           (draft->selectedRow == 2U) ? ANSI_RESET : "");

    printf("\n"
           "  ---------------------------------------------------------\n"
           "  [Up / Down]    Select field\n"
           "  [Left / Right] Adjust Difficulty or Max Ducks\n"
           "  [Type / Bksp]  Edit Player Name (when selected)\n"
           "  [Enter]        Apply & Send to STK3700\n"
           "  [Esc]          Cancel and return to Menu\n"
           "  ---------------------------------------------------------\n");

    print_status_line(statusMsg);
    fflush(stdout);
}

void UI_RenderScoreboard(const ScoreBoard_t *sb, const char *scoreFile)
{
    clear_screen();

    printf(ANSI_CYAN ANSI_BOLD
           "==================================================================================\n"
           "                          SCOREBOARD & GAME STATISTICS                            \n"
           "==================================================================================\n"
           ANSI_RESET "\n");

    printf("  File: %s\n\n", scoreFile);
    ScoreBoard_PrintTable(sb, 15U);

    printf("\n  Press [Esc], [Enter], or [B] to return to the Main Menu.\n");
    fflush(stdout);
}

void UI_RenderGame(const AppConfig_t *cfg,
                   const GameState_t *state,
                   const char *statusMsg)
{
    clear_screen();

    double liveAcc = (state->ducksSpawned > 0U)
                     ? (100.0 * (double)state->ducksShot) / (double)state->ducksSpawned
                     : 0.0;

    printf(ANSI_CYAN ANSI_BOLD
           "===========================================================\n"
           "                    DUCK HUNT - IN GAME                    \n"
           "===========================================================\n"
           ANSI_RESET);

    /* Felső HUD: játékos, nehézség és élő statisztikák */
    printf("  Player: %-14.14s | Diff: %-7s | Accuracy: %5.1f%%\n",
           cfg->userName,
           difficulty_to_str(state->difficulty),
           liveAcc);
    printf("  Ducks Shot: " ANSI_GREEN ANSI_BOLD "%2u" ANSI_RESET
           " / %-2u       | Spawned: %2u / %-2u\n\n",
           (unsigned int)state->ducksShot,
           (unsigned int)state->maxDucks,
           (unsigned int)state->ducksSpawned,
           (unsigned int)state->maxDucks);

    /* 7 oszlopos játéktér kerete (minden cella pontosan 7 látható karakter széles) */
    const char *border = "  +-------+-------+-------+-------+-------+-------+-------+\n";
    printf("%s", border);

    /* 1. sor: Kacsák (DUCK_ACTIVE vagy találat után villogó DUCK_BLINKING) */
    printf("  |");
    for (uint8_t col = 0U; col < GAME_COLS; col++) {
        if (col == state->duckCol && state->duckState != DUCK_HIDDEN && state->duckVisible) {
            if (state->duckState == DUCK_BLINKING) {
                printf(ANSI_RED ANSI_BOLD " *HIT* " ANSI_RESET "|");
            } else {
                printf(ANSI_GREEN ANSI_BOLD "  >o<  " ANSI_RESET "|");
            }
        } else {
            printf("       |");
        }
    }
    printf("\n");

    /* 2. sor: Lövedék felső fázis (SHOT_UPPER) */
    printf("  |");
    for (uint8_t col = 0U; col < GAME_COLS; col++) {
        if (state->shotPhase == SHOT_UPPER && col == state->shotCol) {
            printf(ANSI_YELLOW ANSI_BOLD "   ^   " ANSI_RESET "|");
        } else {
            printf("       |");
        }
    }
    printf("\n");

    /* 3. sor: Lövedék alsó fázis (SHOT_LOWER) */
    printf("  |");
    for (uint8_t col = 0U; col < GAME_COLS; col++) {
        if (state->shotPhase == SHOT_LOWER && col == state->shotCol) {
            printf(ANSI_YELLOW ANSI_BOLD "   |   " ANSI_RESET "|");
        } else {
            printf("       |");
        }
    }
    printf("\n");

    /* 4. sor: Vadász pozíciója (hunterCol) */
    printf("  |");
    for (uint8_t col = 0U; col < GAME_COLS; col++) {
        if (col == state->hunterCol) {
            printf(ANSI_CYAN ANSI_BOLD "  /A\\  " ANSI_RESET "|");
        } else {
            printf("       |");
        }
    }
    printf("\n");

    printf("%s", border);

    /* Oszlopszámok (1..7 billentyűk a közvetlen P 0..6 pozicionáláshoz) */
    printf("   ");
    for (uint8_t col = 0U; col < GAME_COLS; col++) {
        printf("  [%u]   ", (unsigned int)(col + 1U));
    }
    printf("\n\n");

    /* Újratöltés (cooldown 0..8) és korai lövés lakat (padlock) kijelzése */
    printf("  Weapon: [");
    for (uint8_t i = 0U; i < GAME_COOLDOWN_MAX; i++) {
        if (i < state->cooldownSteps) {
            printf(ANSI_GREEN "#" ANSI_RESET);
        } else {
            printf(ANSI_DIM "." ANSI_RESET);
        }
    }
    printf("] ");

    if (state->cooldownSteps >= GAME_COOLDOWN_MAX) {
        printf(ANSI_GREEN ANSI_BOLD "READY" ANSI_RESET);
    } else {
        printf(ANSI_YELLOW "RELOADING (%u/%u)" ANSI_RESET,
               (unsigned int)state->cooldownSteps,
               (unsigned int)GAME_COOLDOWN_MAX);
    }

    if (state->padlockVisible) {
        printf("   " ANSI_RED ANSI_BOLD "[LOCKED!]" ANSI_RESET);
    }
    printf("\n");

    printf("\n"
           "  ---------------------------------------------------------\n"
           "  [<-/-> or A/D] Move | [1-7] Jump | [Space/F] Fire | [M] Menu | [Q] Quit\n");

    print_status_line(statusMsg);
    fflush(stdout);
}

void UI_RenderEndGame(const AppConfig_t *cfg,
                      const GameState_t *state,
                      bool scoreSaved,
                      const char *statusMsg)
{
    clear_screen();

    double finalAcc = (state->maxDucks > 0U)
                      ? (100.0 * (double)state->ducksShot) / (double)state->maxDucks
                      : 0.0;

    printf(ANSI_YELLOW ANSI_BOLD
           "===========================================================\n"
           "                        ROUND OVER                         \n"
           "===========================================================\n"
           ANSI_RESET "\n");

    printf("  Player     : %s\n", cfg->userName);
    printf("  Difficulty : %s (%u)\n",
           difficulty_to_str(state->difficulty),
           (unsigned int)state->difficulty);
    printf("  Score      : " ANSI_GREEN ANSI_BOLD "%u / %u" ANSI_RESET " ducks hit\n",
           (unsigned int)state->ducksShot,
           (unsigned int)state->maxDucks);
    printf("  Accuracy   : " ANSI_BOLD "%.1f%%" ANSI_RESET "\n", finalAcc);

    if (scoreSaved) {
        printf("\n  " ANSI_GREEN "Result saved to '%s'." ANSI_RESET "\n", cfg->scoreFile);
    }

    printf("\n"
           "  ---------------------------------------------------------\n"
           "  [S] / [Enter]  Return to Menu (continue on STK3700)\n"
           "  [T]            View Scoreboard\n"
           "  [Q]            Quit\n"
           "  ---------------------------------------------------------\n");

    print_status_line(statusMsg);
    fflush(stdout);
}