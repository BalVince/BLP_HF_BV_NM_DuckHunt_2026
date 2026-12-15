#include "serial.h"

#include <asm/termbits.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

/*
 * Mivel az <asm/termbits.h>-t használjuk (a termios2 miatt) és nem a <termios.h>-t,
 * a TCFLSH ioctl paramétereit biztonsági tartalékként definiáljuk, ha hiányoznának.
 */
#ifndef TCIFLUSH
#define TCIFLUSH  0
#endif
#ifndef TCIOFLUSH
#define TCIOFLUSH 2
#endif

/* Aktuális monoton idő lekérése milliszekundumban (handshake timeout méréshez) */
static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

/* Teljes puffer kiírása (kezeli a részleges írást, az EINTR-t és az EAGAIN-t) */
static bool write_all(int fd, const char *buf, size_t len)
{
    size_t written = 0U;

    while (written < len) {
        ssize_t n = write(fd, buf + written, len - written);
        if (n > 0) {
            written += (size_t)n;
            continue;
        }
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                /* Ha a kernel TX puffer átmenetileg megtelt, várunk max 100 ms-ot */
                struct pollfd pfd = { .fd = fd, .events = POLLOUT };
                if (poll(&pfd, 1, 100) <= 0) {
                    return false;
                }
                continue;
            }
        }
        return false;
    }

    return true;
}

/* Egyetlen befejezett ASCII sor értelmezése a PROTOCOL.md alapján */
static bool parse_protocol_line(const char *line, SerialEvent_t *outEv)
{
    memset(outEv, 0, sizeof(*outEv));

    /* 1. Állapot-pillanatkép: "U <13 darab előjel nélküli egész>" */
    if (line[0] == 'U' && line[1] == ' ') {
        unsigned int menu = 0, diff = 0, hunter = 0, duckCol = 0;
        unsigned int duckState = 0, duckVis = 0, shotCol = 0, shotPhase = 0;
        unsigned int cooldown = 0, padlock = 0, spawned = 0, shot = 0, maxDucks = 0;
        char extra = '\0';

        /* A záró %c kiszűri, ha a 13. szám után még felesleges szemét van a sorban */
        int parsed = sscanf(line,
                            "U %u %u %u %u %u %u %u %u %u %u %u %u %u %c",
                            &menu, &diff, &hunter, &duckCol,
                            &duckState, &duckVis, &shotCol, &shotPhase,
                            &cooldown, &padlock, &spawned, &shot, &maxDucks,
                            &extra);
        if (parsed != 13) {
            return false;
        }

        /* Szigorú értéktartomány-ellenőrzés (a negatív értékek unsigned wrapját is kiszűri) */
        if (menu > MENU_ENDGAME ||
            diff < GAME_DIFF_MIN || diff > GAME_DIFF_MAX ||
            hunter > GAME_MAX_COL ||
            duckCol > GAME_MAX_COL ||
            duckState > DUCK_BLINKING ||
            duckVis > 1U ||
            shotCol > GAME_MAX_COL ||
            shotPhase > SHOT_UPPER ||
            cooldown > GAME_COOLDOWN_MAX ||
            padlock > 1U ||
            spawned > GAME_DUCKS_MAX ||
            shot > GAME_DUCKS_MAX ||
            maxDucks < GAME_DUCKS_MIN || maxDucks > GAME_DUCKS_MAX) {
            return false;
        }

        outEv->type = SERIAL_EV_UPDATE;
        outEv->state.menuState      = (MenuState_t)menu;
        outEv->state.difficulty     = (Difficulty_t)diff;
        outEv->state.hunterCol      = (uint8_t)hunter;
        outEv->state.duckCol        = (uint8_t)duckCol;
        outEv->state.duckState      = (DuckState_t)duckState;
        outEv->state.duckVisible    = (duckVis != 0U);
        outEv->state.shotCol        = (uint8_t)shotCol;
        outEv->state.shotPhase      = (ShotPhase_t)shotPhase;
        outEv->state.cooldownSteps  = (uint8_t)cooldown;
        outEv->state.padlockVisible = (padlock != 0U);
        outEv->state.ducksSpawned   = (uint8_t)spawned;
        outEv->state.ducksShot      = (uint8_t)shot;
        outEv->state.maxDucks       = (uint8_t)maxDucks;
        outEv->state.valid          = true;
        return true;
    }

    /* 2. Nyugtázás: "OK <CMD>" (pl. "OK C", "OK M") */
    if (strncmp(line, "OK ", 3) == 0 && line[3] != '\0' && line[4] == '\0') {
        outEv->type  = SERIAL_EV_OK;
        outEv->okCmd = line[3];
        return true;
    }

    /* 3. Hibajelzés: "ERR <CODE>" (pl. "ERR BAD_STATE") */
    if (strncmp(line, "ERR ", 4) == 0 && line[4] != '\0') {
        outEv->type = SERIAL_EV_ERR;
        snprintf(outEv->errCode, sizeof(outEv->errCode), "%s", line + 4);
        return true;
    }

    return false;
}

bool Serial_Open(SerialConn_t *conn, const char *devPath, uint32_t baudRate)
{
    if (conn == NULL || devPath == NULL) {
        return false;
    }

    memset(conn, 0, sizeof(*conn));
    conn->fd = -1;

    /*
     * O_RDWR     : olvasás és írás
     * O_NOCTTY   : a soros port ne váljon a folyamat vezérlő termináljává
     * O_NONBLOCK : a read() soha ne akassza meg a poll() eseményhurkot
     */
    int fd = open(devPath, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd == -1) {
        perror("Failed to open serial device");
        return false;
    }

    /* Aktuális portbeállítások kiolvasása termios2-vel (ahogy a 3. laboron tanultuk) */
    struct termios2 tio;
    if (ioctl(fd, TCGETS2, &tio) == -1) {
        perror("ioctl(TCGETS2) failed");
        close(fd);
        return false;
    }

    /*
     * Teljes nyers (raw) mód beállítása:
     * - c_iflag = 0 : nincs IXON/IXOFF szoftveres folyamvezérlés, nincs CR->LF átalakítás
     * - c_oflag = 0 : nincs kimeneti karakter-feldolgozás
     * - c_lflag = 0 : nincs kanonikus sorpufferelés, nincs helyi ECHO (visszhang)
     */
    tio.c_iflag = 0;
    tio.c_oflag = 0;
    tio.c_lflag = 0;

    /*
     * 8 adatbit (CS8), vétel engedélyezése (CREAD), modemvezérlő jelek figyelmen kívül
     * hagyása (CLOCAL), egyedi baud rate engedélyezése (BOTHER).
     * A PARENB, CSTOPB és CRTSCTS nullázódik -> 8-N-1, hardveres flow control nélkül.
     */
    tio.c_cflag = CS8 | CREAD | CLOCAL | BOTHER;

    /* Bemeneti és kimeneti sebesség beállítása */
    tio.c_ispeed = baudRate;
    tio.c_ospeed = baudRate;

    /*
     * FONTOS (Linux n_tty viselkedés):
     * O_NONBLOCK mellé VMIN = 1, VTIME = 0 kell!
     * VMIN = 0, VTIME = 0 esetén a Linux TTY driver üres pufferre
     * EAGAIN helyett 0-t ad vissza, amit a parser EOF-nak értelmezne.
     * VMIN = 1 mellett üres pufferre -1 (EAGAIN) érkezik, tényleges
     * USB-lecsatlakozáskor pedig továbbra is 0 / -EIO / POLLHUP.
     */
    tio.c_cc[VMIN]  = 1;
    tio.c_cc[VTIME] = 0;

    if (ioctl(fd, TCSETS2, &tio) == -1) {
        perror("ioctl(TCSETS2) failed");
        close(fd);
        return false;
    }

    conn->fd = fd;
    Serial_Flush(conn);
    return true;
}

void Serial_Close(SerialConn_t *conn)
{
    if (conn != NULL && conn->fd >= 0) {
        close(conn->fd);
        conn->fd = -1;
    }
}

void Serial_Flush(SerialConn_t *conn)
{
    if (conn == NULL || conn->fd < 0) {
        return;
    }

    /* Kernel RX és TX pufferek ürítése (a tcflush() mögötti közvetlen ioctl hívás) */
    ioctl(conn->fd, TCFLSH, TCIOFLUSH);

    /* Saját felhasználói téri pufferek nullázása */
    conn->rxRawPos     = 0U;
    conn->rxRawLen     = 0U;
    conn->lineLen      = 0U;
    conn->lineOverflow = false;
}

bool Serial_SendSimple(SerialConn_t *conn, char cmd)
{
    if (conn == NULL || conn->fd < 0) {
        return false;
    }

    char txBuf[2] = { cmd, '\n' };
    return write_all(conn->fd, txBuf, sizeof(txBuf));
}

bool Serial_SendPos(SerialConn_t *conn, uint8_t col)
{
    if (conn == NULL || conn->fd < 0 || col > GAME_MAX_COL) {
        return false;
    }

    char txBuf[16];
    int len = snprintf(txBuf, sizeof(txBuf), "P %u\n", (unsigned int)col);
    if (len <= 0 || (size_t)len >= sizeof(txBuf)) {
        return false;
    }

    return write_all(conn->fd, txBuf, (size_t)len);
}

bool Serial_SendConfig(SerialConn_t *conn, uint8_t diff, uint8_t maxDucks)
{
    if (conn == NULL || conn->fd < 0 ||
        diff < GAME_DIFF_MIN || diff > GAME_DIFF_MAX ||
        maxDucks < GAME_DUCKS_MIN || maxDucks > GAME_DUCKS_MAX) {
        return false;
    }

    char txBuf[24];
    int len = snprintf(txBuf, sizeof(txBuf), "C %u %u\n",
                       (unsigned int)diff, (unsigned int)maxDucks);
    if (len <= 0 || (size_t)len >= sizeof(txBuf)) {
        return false;
    }

    return write_all(conn->fd, txBuf, (size_t)len);
}

int Serial_NextEvent(SerialConn_t *conn, SerialEvent_t *outEv)
{
    if (conn == NULL || conn->fd < 0 || outEv == NULL) {
        return -1;
    }

    for (;;) {
        /* 1. Először a már beolvasott nyers bájtokból építünk sorokat */
        while (conn->rxRawPos < conn->rxRawLen) {
            char ch = conn->rxRaw[conn->rxRawPos++];

            /* Túl hosszú sor esetén a következő '\n'-ig mindent eldobunk */
            if (conn->lineOverflow) {
                if (ch == '\n') {
                    conn->lineOverflow = false;
                    conn->lineLen = 0U;
                }
                continue;
            }

            /* A CR ('\r') karaktereket a specifikáció szerint csendben eldobjuk */
            if (ch == '\r') {
                continue;
            }

            /* LF ('\n') jelzi a sor végét -> feldolgozás */
            if (ch == '\n') {
                if (conn->lineLen == 0U) {
                    continue; /* Üres sor figyelmen kívül hagyása */
                }

                conn->lineBuf[conn->lineLen] = '\0';
                conn->lineLen = 0U;

                if (parse_protocol_line(conn->lineBuf, outEv)) {
                    return 1; /* Sikeresen parszolt esemény! */
                }
                /* Ismeretlen/sérült sor (pl. boot zaj) esetén haladunk tovább */
                continue;
            }

            /* Normál karakter hozzáfűzése a sorpufferhez */
            if (conn->lineLen < (sizeof(conn->lineBuf) - 1U)) {
                conn->lineBuf[conn->lineLen++] = ch;
            } else {
                conn->lineOverflow = true;
            }
        }

        /* 2. Ha kifogyott az rxRaw, új adagot olvasunk a kernelből */
        ssize_t n = read(conn->fd, conn->rxRaw, sizeof(conn->rxRaw));
        if (n > 0) {
            conn->rxRawPos = 0U;
            conn->rxRawLen = (size_t)n;
            continue;
        }
        if (n == 0) {
            /* EOF: a soros eszköz megszakadt (pl. kihúzták az USB kábelt) */
            return -1;
        }

        /* n < 0: hibakód vizsgálata */
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0; /* Jelenleg nincs több olvasásra kész bájt */
        }

        return -1; /* Egyéb I/O hiba (pl. EIO) */
    }
}

bool Serial_Handshake(SerialConn_t *conn, GameState_t *outState, int timeoutMs)
{
    if (conn == NULL || conn->fd < 0 || outState == NULL) {
        return false;
    }

    /* Korábbi beragadt bájtok ürítése, majd állapotlekérdezés küldése */
    Serial_Flush(conn);
    if (!Serial_SendSimple(conn, 'Q')) {
        return false;
    }

    int64_t deadline = now_ms() + (int64_t)timeoutMs;

    for (;;) {
        int64_t remaining = deadline - now_ms();
        if (remaining <= 0) {
            return false; /* Időtúllépés: a kártya nem válaszolt időben */
        }

        struct pollfd pfd = {
            .fd     = conn->fd,
            .events = POLLIN
        };

        int ret = poll(&pfd, 1, (int)remaining);
        if (ret < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (ret == 0) {
            return false; /* Timeout */
        }

        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            return false;
        }

        if (pfd.revents & POLLIN) {
            SerialEvent_t ev;
            int res;
            while ((res = Serial_NextEvent(conn, &ev)) > 0) {
                if (ev.type == SERIAL_EV_UPDATE) {
                    *outState = ev.state;
                    return true;
                }
            }
            if (res < 0) {
                return false;
            }
        }
    }
}