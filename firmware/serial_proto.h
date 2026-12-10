/*
 * serial_proto.h
 *
 *  Created on: 2026. dec. 11.
 *      Author: Vince
 */

#ifndef SERIAL_PROTO_H_
#define SERIAL_PROTO_H_

#define SERIAL_PROTO_MAX_LINE_LEN  64U
#define SERIAL_PROTO_MAX_COL       6

#include <stdbool.h>
#include <stdint.h>
#include "display_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

  /** A PROTOCOL.md-ben rögzített maximális sorhossz ('\n'-nel együtt) */
#define SERIAL_PROTO_MAX_LINE_LEN  64U

  /** A Linux oldalról érkező parancsok típusai */
  typedef enum {
    SERIAL_CMD_NONE = 0,
    SERIAL_CMD_LEFT,    /**< 'L' - vadász / nehézség balra */
    SERIAL_CMD_RIGHT,   /**< 'R' - vadász / nehézség jobbra */
    SERIAL_CMD_POS,     /**< 'P <col>' - közvetlen oszlop (0..6) */
    SERIAL_CMD_FIRE,    /**< 'F' - lövés */
    SERIAL_CMD_START,   /**< 'S' - indítás / megerősítés */
    SERIAL_CMD_CONFIG,  /**< 'C <diff> <max>' - nehézség (1..5) és kacsaszám (1..99) */
    SERIAL_CMD_MENU,    /**< 'M' - visszalépés a nehézségválasztó menübe */
    SERIAL_CMD_QUERY    /**< 'Q' - teljes állapot azonnali lekérdezése */
  } SerialCmdType_t;

  /** Értelmezett soros parancs struktúra */
  typedef struct {
    SerialCmdType_t type;
    uint8_t arg1; /**< P: col (0..6), C: diff (1..5) */
    uint8_t arg2; /**< C: maxDucks (1..99) */
  } SerialCommand_t;

  /**
   * @brief Inicializálja a soros protokoll vételi állapotgépét.
   */
  void SerialProto_Init(void);

  /**
   * @brief Nem-blokkoló módon olvassa a VCOM bemenetet és értelmezi a következő teljes sort.
   *
   * @param[out] outCmd Érvényes parancs esetén ide kerül a típus és a paraméterek.
   * @return true, ha egy érvényes parancs feldolgozásra kész; false egyébként.
   */
  bool SerialProto_PollCommand(SerialCommand_t *outCmd);

  /**
   * @brief Elküldi a 13 mezős 'U ...' állapot-pillanatképet a Linux kliensnek.
   */
  void SerialProto_SendUpdate(uint8_t menuState,
                              uint8_t difficulty,
                              uint8_t maxDucks,
                              const DisplaySnapshot_t *snap);

  /**
   * @brief Nyugtázó 'OK <CMD>\n' üzenet küldése (pl. 'C' vagy 'M' parancsra).
   */
  void SerialProto_SendOk(char cmd);

  /**
   * @brief Hibajelző 'ERR <CODE>\n' üzenet küldése.
   */
  void SerialProto_SendErr(const char *errCode);

#ifdef __cplusplus
}
#endif

#endif /* SERIAL_PROTO_H_ */
