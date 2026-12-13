#ifndef SERIAL_H
#define SERIAL_H

#include "game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SERIAL_RAW_BUF_SIZE   256U  /* read() hívásonként beolvasott nyers puffer */
#define SERIAL_LINE_BUF_SIZE  128U  /* Egyetlen sor összeállítására szolgáló puffer */
#define SERIAL_ERR_CODE_LEN   32U

/* A soros port kontextusa (fájlleíró + belső sorösszeállító pufferek) */
typedef struct {
    int     fd;
    char    rxRaw[SERIAL_RAW_BUF_SIZE];
    size_t  rxRawPos;
    size_t  rxRawLen;
    char    lineBuf[SERIAL_LINE_BUF_SIZE];
    size_t  lineLen;
    bool    lineOverflow;
} SerialConn_t;

/* A mikrokontrollertől érkező, már értelmezett események típusa */
typedef enum {
    SERIAL_EV_UPDATE = 0,  /* "U ..." teljes játékállapot-pillanatkép */
    SERIAL_EV_OK,          /* "OK <CMD>" nyugtázás */
    SERIAL_EV_ERR          /* "ERR <CODE>" hibaüzenet */
} SerialEventType_t;

/* Egyetlen sikeresen parszolt soros üzenet */
typedef struct {
    SerialEventType_t type;
    GameState_t       state;                     /* SERIAL_EV_UPDATE esetén érvényes */
    char              okCmd;                     /* SERIAL_EV_OK esetén érvényes */
    char              errCode[SERIAL_ERR_CODE_LEN]; /* SERIAL_EV_ERR esetén érvényes */
} SerialEvent_t;

/* Soros port megnyitása és 8-N-1 raw módba állítása termios2 segítségével */
bool Serial_Open(SerialConn_t *conn, const char *devPath, uint32_t baudRate);

/* Soros port biztonságos lezárása */
void Serial_Close(SerialConn_t *conn);

/* Kernel- és szoftveres RX/TX pufferek kiürítése */
void Serial_Flush(SerialConn_t *conn);

/* Indulási szinkronizáció: puffer ürítés + 'Q' küldése + várakozás 'U' válaszra */
bool Serial_Handshake(SerialConn_t *conn, GameState_t *outState, int timeoutMs);

/* Parancsok küldése Linux -> EFM32 irányba */
bool Serial_SendSimple(SerialConn_t *conn, char cmd);
bool Serial_SendPos(SerialConn_t *conn, uint8_t col);
bool Serial_SendConfig(SerialConn_t *conn, uint8_t diff, uint8_t maxDucks);

/*
 * Következő teljes üzenet kiolvasása (nem blokkoló).
 * Visszatérési érték:
 *    1 : egy érvényes esemény betöltve az outEv-be (hívd újra ciklusban!)
 *    0 : nincs több teljes sor a pufferben (EAGAIN)
 *   -1 : kapcsolat megszakadt (EOF) vagy végzetes I/O hiba
 */
int Serial_NextEvent(SerialConn_t *conn, SerialEvent_t *outEv);

#endif /* SERIAL_H */