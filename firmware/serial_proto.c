/*
 * serial_proto.c
 *
 *  Created on: 2026. dec. 11.
 *      Author: Vince
 */

#include "serial_proto.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sl_iostream.h"
#include "sl_iostream_init_usart_instances.h"

static char rxLineBuf[SERIAL_PROTO_MAX_LINE_LEN];
static uint8_t rxLineLen = 0U;
static bool rxOverflow = false;

static void write_raw(const char *str)
{
  if (str == NULL) {
    return;
  }
  size_t len = strlen(str);
  if (len > 0U) {
    sl_iostream_write(sl_iostream_vcom_handle, str, len);
  }
}

static const char *skip_spaces(const char *p)
{
  while (*p == ' ') {
    p++;
  }
  return p;
}

static bool parse_long_arg(const char **cursor, long *outVal)
{
  const char *start = skip_spaces(*cursor);
  if (*start == '\0') {
    return false;
  }

  char *endPtr = NULL;
  errno = 0;
  long val = strtol(start, &endPtr, 10);

  if (endPtr == start || errno != 0) {
    return false;
  }
  /* Az argumentum után csak szóköz vagy sorvége állhat */
  if (*endPtr != '\0' && *endPtr != ' ') {
    return false;
  }

  *outVal = val;
  *cursor = endPtr;
  return true;
}

static bool parse_line(const char *line, SerialCommand_t *outCmd)
{
  char cmdChar = line[0];
  const char *rest = &line[1];

  memset(outCmd, 0, sizeof(*outCmd));

  switch (cmdChar) {
    case 'L':
      if (*skip_spaces(rest) != '\0') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      outCmd->type = SERIAL_CMD_LEFT;
      return true;

    case 'R':
      if (*skip_spaces(rest) != '\0') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      outCmd->type = SERIAL_CMD_RIGHT;
      return true;

    case 'F':
      if (*skip_spaces(rest) != '\0') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      outCmd->type = SERIAL_CMD_FIRE;
      return true;

    case 'S':
      if (*skip_spaces(rest) != '\0') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      outCmd->type = SERIAL_CMD_START;
      return true;

    case 'M':
      if (*skip_spaces(rest) != '\0') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      outCmd->type = SERIAL_CMD_MENU;
      return true;

    case 'Q':
      if (*skip_spaces(rest) != '\0') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      outCmd->type = SERIAL_CMD_QUERY;
      return true;

    case 'P': {
      if (*rest != ' ') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      long col = 0;
      if (!parse_long_arg(&rest, &col) || *skip_spaces(rest) != '\0') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      if (col < 0 || col > SERIAL_PROTO_MAX_COL) {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      outCmd->type = SERIAL_CMD_POS;
      outCmd->arg1 = (uint8_t)col;
      return true;
    }

    case 'C': {
      if (*rest != ' ') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      long diff = 0;
      long maxDucks = 0;
      if (!parse_long_arg(&rest, &diff) || !parse_long_arg(&rest, &maxDucks)
          || *skip_spaces(rest) != '\0') {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      if (diff < 1 || diff > 5 || maxDucks < 1 || maxDucks > 99) {
        SerialProto_SendErr("BAD_ARG");
        return false;
      }
      outCmd->type = SERIAL_CMD_CONFIG;
      outCmd->arg1 = (uint8_t)diff;
      outCmd->arg2 = (uint8_t)maxDucks;
      return true;
    }

    default:
      SerialProto_SendErr("UNKNOWN");
      return false;
  }
}

void SerialProto_Init(void)
{
  rxLineLen = 0U;
  rxOverflow = false;
  memset(rxLineBuf, 0, sizeof(rxLineBuf));
}

bool SerialProto_PollCommand(SerialCommand_t *outCmd)
{
  if (outCmd == NULL) {
    return false;
  }

  uint8_t ch = 0U;
  size_t bytesRead = 0U;

  while (sl_iostream_read(sl_iostream_vcom_handle, &ch, 1U, &bytesRead) == SL_STATUS_OK
           && bytesRead == 1U) {
      if (rxOverflow) {
        if (ch == '\n' || ch == '\r') {
          rxOverflow = false;
          rxLineLen = 0U;
          SerialProto_SendErr("OVERFLOW");
        }
        continue;
      }

      if (ch == '\n' || ch == '\r') {
        rxLineBuf[rxLineLen] = '\0';
        uint8_t finishedLen = rxLineLen;
        rxLineLen = 0U;

        /* Üres sorokat (pl. önálló '\n' vagy CRLF második bájtja) figyelmen kívül hagyunk */
        if (finishedLen == 0U) {
          continue;
        }

        if (parse_line(rxLineBuf, outCmd)) {
          return true;
        }
        continue;
      }

      /* Max 63 karakter + záró '\n' fér bele a 64 bájtos keretbe */
      if (rxLineLen < (SERIAL_PROTO_MAX_LINE_LEN - 1U)) {
        rxLineBuf[rxLineLen++] = (char)ch;
      } else {
        rxOverflow = true;
      }
    }

  return false;
}

void SerialProto_SendUpdate(uint8_t menuState,
                            uint8_t difficulty,
                            uint8_t maxDucks,
                            const DisplaySnapshot_t *snap)
{
  if (snap == NULL) {
    return;
  }

  char txBuf[SERIAL_PROTO_MAX_LINE_LEN];
  int len = snprintf(txBuf,
                     sizeof(txBuf),
                     "U %u %u %u %u %u %u %u %u %u %u %u %u %u\n",
                     (unsigned int)menuState,
                     (unsigned int)difficulty,
                     (unsigned int)snap->hunterCol,
                     (unsigned int)snap->duckCol,
                     (unsigned int)snap->duckState,
                     (unsigned int)snap->duckVisible,
                     (unsigned int)snap->shotCol,
                     (unsigned int)snap->shotPhase,
                     (unsigned int)snap->cooldownSteps,
                     (unsigned int)snap->padlockVisible,
                     (unsigned int)snap->ducksSpawned,
                     (unsigned int)snap->ducksShot,
                     (unsigned int)maxDucks);

  if (len > 0 && (size_t)len < sizeof(txBuf)) {
    sl_iostream_write(sl_iostream_vcom_handle, txBuf, (size_t)len);
  }
}

void SerialProto_SendOk(char cmd)
{
  char txBuf[8];
  int len = snprintf(txBuf, sizeof(txBuf), "OK %c\n", cmd);
  if (len > 0 && (size_t)len < sizeof(txBuf)) {
    sl_iostream_write(sl_iostream_vcom_handle, txBuf, (size_t)len);
  }
}

void SerialProto_SendErr(const char *errCode)
{
  if (errCode == NULL) {
    return;
  }
  write_raw("ERR ");
  write_raw(errCode);
  write_raw("\n");
}
