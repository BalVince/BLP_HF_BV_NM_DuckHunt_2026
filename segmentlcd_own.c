/*
 * segmentlcd_own.c
 *
 *  Created on: 2026. nov. 17.
 *      Author: Vince
 */

#ifndef ALPHA_DIGITS
#define ALPHA_DIGITS            7
#endif

#ifndef NUM_DIGITS
#define NUM_DIGITS              4
#endif

#include "segmentlcd.h"
#include "segmentlcd_own.h"
#include "display_engine.h"
#include "em_lcd.h"
#include <string.h>

#include "sl_udelay.h"

#define ROLLING_MAX_LEN         100


/**************************************************************************//**
 * @brief
 * Defines each text symbol's segment in terms of COM and BIT numbers,
 * in a way that we can enumerate each bit for each text segment in the
 * following bit pattern:
 * @verbatim
 *  -------0------
 *
 * |   \7  |8  /9 |
 * |5   \  |  /   |1
 *
 *  --6---  ---10--
 *
 * |    /  |  \11 |
 * |4  /13 |12 \  |2
 *
 *  -------3------
 * @endverbatim
 * E.g.: First text character bit pattern #3 (above) is
 * Segment 1D for Display
 * Location COM 3, BIT 0
 *****************************************************************************/
typedef struct {
  uint8_t com[14]; /**< LCD COM line (for multiplexing) */
  uint8_t bit[14]; /**< LCD bit number */
} CHAR_TypeDef;

/**************************************************************************//**
 * @brief Defines segment COM and BIT fields numeric display
 *****************************************************************************/
typedef struct {
  uint8_t com[7]; /**< LCD COM line (for multiplexing) */
  uint8_t bit[7]; /**< LCD bit number */
} NUMBER_TypeDef;

/**************************************************************************//**
 * @brief Defines segment COM and BIT fields for Energy Modes on display
 *****************************************************************************/
typedef struct {
  uint8_t com[5]; /**< LCD COM line (for multiplexing) */
  uint8_t bit[5]; /**< LCD bit number */
} EM_TypeDef;

/**************************************************************************//**
 * @brief Defines segment COM and BIT fields for A-wheel (suited for Anim)
 *****************************************************************************/
typedef struct {
  uint8_t com[8]; /**< LCD COM line (for multiplexing) */
  uint8_t bit[8]; /**< LCD bit number */
} ARING_TypeDef;

/**************************************************************************//**
 * @brief Defines segment COM and BIT fields for Battery (suited for Anim)
 *****************************************************************************/
typedef struct {
  uint8_t com[4]; /**< LCD COM line (for multiplexing) */
  uint8_t bit[4]; /**< LCD bit number */
} BATTERY_TypeDef;

/**************************************************************************//**
 * @brief Defines segment COM and BIT fields for array
 *****************************************************************************/
typedef struct {
  uint8_t com[35]; /**< LCD COM line (for multiplexing) */
  uint8_t bit[35]; /**< LCD bit number */
} ARRAY_TypeDef;

/**************************************************************************//**
 * @brief Defines segment COM and BIT fields for top and bottom row blocks.
 * The bit pattern shown above for characters can be split into upper and lower
 * portions for animation purposes. There are separate COM and BIT numbers
 * which together represent a set of stacked blocks which can be shown on two
 * rows in the segmented LCD screen.
 *
 * There are four blocks shown on the top row:
 * @verbatim
 *  -------0------
 *
 * |   \5  |6  /7 |
 * |2   \  |  /   |1
 *
 *  --3---  ---4--
 * @endverbatim
 *
 * There are four blocks shown on the bottom row :
 * @verbatim
 *  --3---  ---4--
 *
 * |    /  |  \5  |
 * |2  /7  |6  \  |0
 *
 *  -------1------
 * @endverbatim
 *
 * The upper row has four blocks which are placed directly above the four
 * blocks on the lower row. Each block can be in one of three states:
 * blank - outer five segments off, inner three segments off
 * outer - outer five segments on,  inner three segments off
 * inner - outer five segments off, inner three segments on
 * full  - outer five segments on,  inner three segments on
 *
 * @verbatim
 * Top row:    0 1 2 3 4 5 6 7
 * Bottom row: 0 1 2 3 4 5 6 7
 * @endverbatim
 *****************************************************************************/
typedef struct {
  uint8_t com[8]; /**< LCD COM line (for multiplexing) */
  uint8_t bit[8]; /**< LCD bit number */
} Block_TypeDef;

/**************************************************************************//**
 * @brief Defines prototype for all segments in display
 *****************************************************************************/
#if defined(_SILICON_LABS_32B_SERIES_0)
typedef struct {
  CHAR_TypeDef    Text[ALPHA_DIGITS];      /**< Text on display */
  NUMBER_TypeDef  Number[NUM_DIGITS];      /**< Numbers on display */
  EM_TypeDef      EMode;                   /**< Display energy mode */
  ARING_TypeDef   ARing;                   /**< Display ring */
  BATTERY_TypeDef Battery;                 /**< Display battery */
  Block_TypeDef   TopBlocks[ALPHA_DIGITS]; /**< Display top blocks */
  Block_TypeDef   BotBlocks[ALPHA_DIGITS]; /**< Display bottom blocks */
} MCU_DISPLAY;
#endif

#if defined(_SILICON_LABS_32B_SERIES_1)
typedef struct {
  CHAR_TypeDef    Text[ALPHA_DIGITS];      /**< Text on display */
  NUMBER_TypeDef  Number[NUM_DIGITS];      /**< Numbers on display */
  ARRAY_TypeDef   Array;                   /**< Display array */
  Block_TypeDef   TopBlocks[ALPHA_DIGITS]; /**< Display top blocks */
  Block_TypeDef   BotBlocks[ALPHA_DIGITS]; /**< Display bottom blocks */
} MCU_DISPLAY;
#endif

/**************************************************************************//**
 * @brief Working instance of LCD display
 *****************************************************************************/
static const MCU_DISPLAY EFM_Display = EFM_DISPLAY_DEF;

/**************************************************************************//**
 * @brief
 * Defines higlighted segments for the alphabet, starting from "blank" (SPACE)
 * Uses bit pattern as defined for text segments above.
 * E.g. a capital O, would have bits 0 1 2 3 4 5 => 0x003f defined
 *****************************************************************************/
static const uint16_t Segment_Alphabet[] = {
    0x0000, /* space */
    0x1100, /* ! */
    0x0280, /* " */
    0x0000, /* # */
    0x0000, /* $ */
    0x0602, /* % */
    0x0000, /* & */
    0x0020, /* ' */
    0x0039, /* ( */
    0x000f, /* ) */
    0x0000, /* * */
    0x1540, /* + */
    0x2000, /* , */
    0x0440, /* - */
    0x1000, /* . */
    0x2200, /* / */

    0x223f, /* 0 */                                                             // Modified from 0x0006
    0x0206, /* 1 */                                                             // Modified from 0x0006
    0x045b, /* 2 */
    0x040f, /* 3 */                                                             // Modified from 0x044f
    0x0466, /* 4 */
    0x046d, /* 5 */
    0x047d, /* 6 */
    0x0007, /* 7 */
    0x047f, /* 8 */
    0x046f, /* 9 */

    0x0000, /* : */
    0x0000, /* ; */
    0x0a00, /* < */
    0x0000, /* = */
    0x2080, /* > */
    0x0000, /* ? */
    0xffff, /* @ */

    0x0477, /* A */
    0x150F, /* B */                                                             // Modified from 0x0a79
    0x0039, /* C */
    0x110F, /* D */                                                             // Modified from 0x20b0
    0x0079, /* E */
    0x0071, /* F */
    0x043d, /* G */                                                             // Modified from 0x047d
    0x0476, /* H */
    0x1109, /* I */                                                             // Modified from 0x0006
    0x001e, /* J */                                                             // Modified from 0x000e
    0x0a70, /* K */
    0x0038, /* L */
    0x02b6, /* M */
    0x08b6, /* N */
    0x003f, /* O */
    0x0473, /* P */
    0x083f, /* Q */
    0x0c73, /* R */
    0x046d, /* S */
    0x1101, /* T */
    0x003e, /* U */
    0x2230, /* V */
    0x2836, /* W */
    0x2a80, /* X */
    0x1280, /* Y */                                                             // Modified from 0x046e
    0x2209, /* Z */

    0x0039, /* [ */
    0x0880, /* backslash */
    0x000f, /* ] */
    0x0001, /* ^ */
    0x0008, /* _ */
    0x0100, /* ` */

    0x1058, /* a */
    0x047c, /* b */
    0x0058, /* c */
    0x045e, /* d */
    0x2058, /* e */
    0x0471, /* f */
    0x0c0c, /* g */
    0x0474, /* h */
    0x0004, /* i */
    0x000e, /* j */
    0x0c70, /* k */
    0x0038, /* l */
    0x1454, /* m */
    0x0454, /* n */
    0x045c, /* o */
    0x0473, /* p */
    0x0467, /* q */
    0x0450, /* r */
    0x0c08, /* s */
    0x0078, /* t */
    0x001c, /* u */
    0x2010, /* v */
    0x2814, /* w */
    0x2a80, /* x */
    0x080c, /* y */
    0x2048, /* z */

    0x0000,
};

/**************************************************************************//**
 * @brief Non-blocking rolling text state variables
 *****************************************************************************/
typedef enum {
  ROLL_STATE_IDLE = 0,
  ROLL_STATE_SHOW,
  ROLL_STATE_BLANK
} RollingState_t;

static char               s_textBuf[ROLLING_MAX_LEN +1];
static int                s_strLen          = 0;
static int                s_stepIndex       = 0;
static int                s_totalSteps      = 0;
static uint32_t           s_displayFrames   = 0;
static uint32_t           s_blankFrames     = 1;
static bool               s_loop            = false;
static volatile uint32_t  s_framesRemaining = 0;
static volatile bool      s_tickPending     = false;
static RollingState_t     s_state           = ROLL_STATE_IDLE;

/**************************************************************************//**
 * @brief Draw a single shifted frame of s_textBuf onto the LCD
 *****************************************************************************/
static void drawRollingStep(int stepIndex){
  uint16_t bitfield;
  uint8_t com, bit;
  uint8_t index = 0;
  uint8_t virtualPos;
  char ch;
  uint8_t i = 0;

  /* Block if an update is in progress to avoid tearing */
  LCD_SyncBusyDelay(0xFFFFFFFF);

  /* Freeze LCD to avoid partial updates */
  LCD_FreezeEnable(true);

  /* Turn all alphanumeric segments off */
  SegmentLCD_AlphaNumberOff();

  for (index = 0; index < ALPHA_DIGITS; index++) {
    virtualPos = stepIndex + index;

    /* First 6 positions are virtual leading spaces; trailing positions pad with spaces */
    if (virtualPos < 6 || (6 + s_strLen) <= virtualPos) {
        ch = ' ';
    } else {
        ch = s_textBuf[virtualPos - 6];
    }

    if (ch < 0x20 || 0x7F < ch) {
        ch = ' ';
    }

    bitfield = Segment_Alphabet[(uint8_t)ch - 0x20];

    for (i = 0; i < 14; i++) {
      if (bitfield & (1U << i)) {
          bit = EFM_Display.Text[index].bit[i];
          com = EFM_Display.Text[index].com[i];
          LCD_SegmentSet(com, bit, true);
      }
    }
  }

  /* Enable update */
  LCD_FreezeEnable(false);

  #if defined(_SILICON_LABS_32B_SERIES_1)
    if (dynamicChgRedistEnabled) {
      SegmentLCD_updateCHGRDST();
    }
  #endif
}

/**************************************************************************//**
 * @brief LCD Frame Counter Interrupt Handler (wakes MCU from EM2)
 *****************************************************************************/
void LCD_IRQHandler(void) {
  uint32_t flags = LCD_IntGet();
  LCD_IntClear(flags);

  if (flags & LCD_IF_FC) {
      DisplayEngine_OnFrameTick();                                              // Sets displayData.frameTickPending in display_engine
      if (s_framesRemaining > 0) {
          s_framesRemaining--;
      }
      if (s_framesRemaining == 0) {
          s_tickPending = true;
      }
  }
}

/**************************************************************************//**
 * @brief Write rolling text on LCD display
 * @param string Text string to show on display
 * @param delay Delay in microseconds between rolling steps
 *****************************************************************************/
void SegmentLCD_RollingWrite(const char *string, uint32_t delay)
{
  int      data, length, index, loopIndex;
  uint16_t bitfield;
  uint32_t com, bit;
  int      i;

  length = strlen(string);                                                      // Calculating input string length
  index  = 0;
  loopIndex = 0;

  char rollingString[length + 6 + 1];                                           // String for the input string extended with "000000" in the front
  memset(rollingString, ' ', 6);                                                // Fill first 6 bytes with spaces
  memcpy(rollingString + 6, string, length + 1);                                // Copy string + '\0'

  length += 6;                                                                  // Setting the length to correspond with rollingString

  const char *rollingString_ptr = rollingString;                                // Pointer for string rolling
  const char *rollingStringTemp = rollingString;                                // Temporary pointer for character printing

  for (loopIndex = 0; loopIndex < length+1; loopIndex++) {
      /* If an update is in progress we must block, or there might be tearing */
      LCD_SyncBusyDelay(0xFFFFFFFF);

      /* Freeze LCD to avoid partial updates */
      LCD_FreezeEnable(true);

      /* Turn all segments off */
      SegmentLCD_AlphaNumberOff();

      /* Fill out all characters on display */
      for (index = 0; index < ALPHA_DIGITS; index++) {
          if (index < length) {
              data = (int) *rollingStringTemp;
          } else {       /* Padding with space */
              data = 0x20; /* SPACE */
          }
          /* Defined letters currently starts at "SPACE" - ASCII 0x20; */
          data = data - 0x20;
          /* Get font for this letter */
          bitfield = Segment_Alphabet[data];

          for (i = 0; i < 14; i++) {
              bit = EFM_Display.Text[index].bit[i];
              com = EFM_Display.Text[index].com[i];

              if (bitfield & (1 << i)) {
                  /* Turn on segment */
                  LCD_SegmentSet(com, bit, true);
              }
          }
          rollingStringTemp++;
      }
      /* Enable update */
      LCD_FreezeEnable(false);

      #if defined(_SILICON_LABS_32B_SERIES_1)
            /* Evaluating the updated display contents and switching charge
                       redistribution ON or OFF accordingly (only if dynamic change is enabled) */
            if (dynamicChgRedistEnabled) {
                SegmentLCD_updateCHGRDST();
            }
      #endif

      rollingString_ptr++;
      rollingStringTemp = rollingString_ptr;

      sl_udelay_wait(delay);
  }

}

/**************************************************************************//**
 * @brief Start rolling text using a RollingText_t configuration struct
 * @param msg Pointer to RollingText_t configuration instance
 *****************************************************************************/
void SegmentLCD_RollingWriteStart(const RollingText_t *msg) {
  if (msg == NULL || msg->text == NULL) {
      return;
  }

  /* Stop any active scroll before reconfiguring state */
  SegmentLCD_RollingStop();

  strncpy(s_textBuf, msg->text, ROLLING_MAX_LEN);
  s_textBuf[ROLLING_MAX_LEN] = '\0';

  s_strLen        = (int)strlen(s_textBuf);
  s_stepIndex     = 0;
  s_totalSteps    = s_strLen + 6 + 1;
  s_displayFrames = (msg->displayFrames > 0) ? msg->displayFrames : 1;
  s_blankFrames   = msg->blankFrames;
  s_loop          = msg->loop;
  s_tickPending   = false;
  s_state         = ROLL_STATE_SHOW;

  /* Draw initial frame immediately */
  drawRollingStep(s_stepIndex);
  s_framesRemaining = s_displayFrames;

  /* Configure LCD Frame Counter to fire once per LCD frame (top = 0 -> FCTOP + 1 = 1 frame) */
  LCD_FrameCountInit_TypeDef fcInit = {
      .enable   = true,
      .top      = 0,                                                            // ???
      .prescale = lcdFCPrescDiv1
  };
  LCD_FrameCountInit(&fcInit);
  LCD_IntClear(LCD_IF_FC);
  LCD_IntEnable(LCD_IF_FC);
  NVIC_ClearPendingIRQ(LCD_IRQn);
  NVIC_EnableIRQ(LCD_IRQn);
}

/**************************************************************************//**
 * @brief Advance the rolling text state machine (call in main loop)
 *****************************************************************************/
void SegmentLCD_RollingProcess(void) {
  if (!s_tickPending || s_state == ROLL_STATE_IDLE) {
      return;
  }

  s_tickPending = false;

  if (s_state == ROLL_STATE_SHOW) {
      s_stepIndex++;

      if (s_totalSteps <= s_stepIndex) {
          if (s_loop) {
              s_stepIndex = 0;                                                  // Reset scroll seamlessly
          } else {
            SegmentLCD_RollingStop();
            return;
          }
      }

      if (0 < s_blankFrames) {
          LCD_BlankEnable(true);
          s_state           = ROLL_STATE_BLANK;
          s_framesRemaining = s_blankFrames;
      } else {
          drawRollingStep(s_stepIndex);
          s_framesRemaining = s_displayFrames;
      }
  } else if (s_state == ROLL_STATE_BLANK) {
      drawRollingStep(s_stepIndex);
      LCD_BlankEnable(false);
      s_state           = ROLL_STATE_SHOW;
      s_framesRemaining = s_displayFrames;
  }
}

/**************************************************************************//**
 * @brief Stop rolling text and disable the LCD Frame Counter interrupt
 *****************************************************************************/
void SegmentLCD_RollingStop(void) {
  LCD_IntDisable(LCD_IF_FC);
  LCD_FrameCountEnable(false);
  LCD_BlankEnable(false);
  s_tickPending = false;
  s_state       = ROLL_STATE_IDLE;
}

/**************************************************************************//**
 * @brief Function for checking if the rolling write is currently running or in idle
 *****************************************************************************/
bool SegmentLCD_IsRolling(void) {
  return (s_state != ROLL_STATE_IDLE);
}
