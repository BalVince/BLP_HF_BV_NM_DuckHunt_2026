/***************************************************************************//**
 * @file
 * @brief Top level application functions
 *******************************************************************************
 * # License
 * <b>Copyright 2020 Silicon Laboratories Inc. www.silabs.com</b>
 *******************************************************************************
 *
 * The licensor of this software is Silicon Laboratories Inc. Your use of this
 * software is governed by the terms of Silicon Labs Master Software License
 * Agreement (MSLA) available at
 * www.silabs.com/about-us/legal/master-software-license-agreement. This
 * software is distributed to you in Source Code format and is governed by the
 * sections of the MSLA applicable to Source Code.
 *
 ******************************************************************************/


/***************************************************************************//**
 * @file     app.c
 * @brief    EFM32 Segment LCD Display driver extension demonstration
 *
 * @details  This application demonstrates the usage of the Segment LCD driver
 *           extension by individually turning on and off the segments of the
 *           lower (7 alphanumeric characters) and the upper (4 seven-segment
 *           digits) displays.
 *           TODO: write actual details!
 *
 * Created on:  2023. may. 06.
 *
 * Updated on: 2024. Sept. 20. (Orosz Gyorgy <orosz@mit.bme.hu>)
 *                - touch slider added
 *             2026. Nov. 17. (Marcell)
 *                - simple button and led driver added
 *             2026. Dec. 11.
 *                - bidirectional UART protocol (serial_proto) integrated
 *
 * Author:      NASZALY Gabor <naszaly@mit.bme.hu>
 ******************************************************************************/


/***************************************************************************//**
 * Includes
 ******************************************************************************/
#include "app.h"
/*
 * Header for the SegmentLCD driver extension
 */
#include "segmentlcd_individual.h"

/*
 * "segmentlcd.h" is also required, as the SegmentLCD driver extension does not
 * provide any initialization functions. We use the base SegmentLCD driver to
 * to initialize the display.
 */
#include "segmentlcd.h"

/*
 * Header for the capacitive sensor
 */
#include "caplesense.h"

/*
 * Header for device peripheral description
 */
#include "em_device.h"
#include "em_cmu.h"

/*
 * Header for Simple LED driver
 */
#include "sl_simple_led.h"
#include "sl_simple_led_instances.h"

/*
 * Header for Simple Button driver
 */
#include "sl_simple_button.h"
#include "sl_simple_button_instances.h"

#include "segmentlcd_own.h"
#include "display_engine.h"
#include "serial_proto.h"

#include <stdlib.h>

/***************************************************************************//**
 * Globals
 ******************************************************************************/

/*
 * SegmentLCD_UpperSegments() and SegmentLCD_LowerSegments() are used to update
 * the display with new data. Display data is expected by these functions to be
 * located in arrays with SegmentLCD_UpperCharSegments_TypeDef and
 * SegmentLCD_LowerCharSegments_TypeDef elements, respectively.
 */
SegmentLCD_UpperCharSegments_TypeDef upperCharSegments[SEGMENT_LCD_NUM_OF_UPPER_CHARS];
SegmentLCD_LowerCharSegments_TypeDef lowerCharSegments[SEGMENT_LCD_NUM_OF_LOWER_CHARS];


int sliderPos;
int sliderDownsc = 0, sliderDownscOld = 0;

/*
 * Last slider-derived values (-1 when slider is not touched) to prevent
 * stationary touches from overriding serial keyboard commands
 */
static int8_t lastSliderCol = -1;
static int8_t lastSliderDiff = -1;

/*
 * Button interrupt variables
 */
static volatile bool btn0 = false;  // Hardware interrupt handled button flags, true is button was in pressed state
static volatile bool btn1 = false;  // -||-

/*
 * XorShift32 rand variables
 */
uint32_t lastSystickVal = 0xA5A5A5A5; // A defalut non-null 32 bit value for safety

/*
 * DuckHunt menu variables
 */
uint8_t DuckHuntMenuPointer = 0;  // A switch case variable for menu pointer
enum DuckHuntMenuPoints {         // enum constants for menu points
  MENU_WELCOME,
  MENU_SETDIFF,
  MENU_INGAME,
  MENU_ENDGAME
};

/*
 * DuckHunt game configuration variables
 */
uint8_t DuckHuntDifficulty = 5;
uint8_t DuckHuntMaxDucks = 25;

/***************************************************************************//**
 * Function definitions
 ******************************************************************************/

/***************************************************************************//**
 * @brief Write current difficulty label to the lower Segment LCD
 ******************************************************************************/
static void write_difficulty_label(uint8_t difficulty)
{
  switch (difficulty) {
    case DIFF_ROOKIE:
      SegmentLCD_Write("ROOKIE");
      break;
    case DIFF_EASY:
      SegmentLCD_Write("EASY");
      break;
    case DIFF_MEDIUM:
      SegmentLCD_Write("MEDIUM");
      break;
    case DIFF_HARD:
      SegmentLCD_Write("HARD");
      break;
    case DIFF_EXTREME:
      SegmentLCD_Write("EXTREME");
      break;
    default:
      break;
  }
}

/***************************************************************************//**
 * @brief Send current game snapshot over UART to the Linux host
 ******************************************************************************/
static void send_status_snapshot(void)
{
  DisplaySnapshot_t snap;
  DisplayEngine_GetSnapshot(&snap);
  SerialProto_SendUpdate(DuckHuntMenuPointer,
                         DuckHuntDifficulty,
                         DuckHuntMaxDucks,
                         &snap);
}

/***************************************************************************//**
 * Setup silence SysTick timer for counting
 ******************************************************************************/

/***************************************************************************//**
 * @brief SysTick_Counter_Init
 *   Setup SysTick, for general counting without interrupt.
 ******************************************************************************/
void SysTick_Counter_Init(void)
{
  SysTick->LOAD = 0x00FFFFFFu; // Load the maximum 24 bits
  SysTick->VAL  = 0u;          // Reset timer
  SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk; // Enable counting on full speed
}


/* Reusable message "instances" */
static const RollingText_t msgGreeting = {
  .text = "DUCK HUNT",
  .displayFrames = 7,
  .blankFrames = 1,
  .loop = false
};
/**
static const RollingText_t testPattern = {
  .text = "0123456789ABCDEFGHIJKLMNOPQRSTVWXYZ",
  .displayFrames = 7,
  .blankFrames = 1,
  .loop = true
};
*/
static const RollingText_t msgEnd = {
  .text = "HUNT IS OVER",
  .displayFrames = 7,
  .blankFrames = 1,
  .loop = true
};

/***************************************************************************//**
 * Initialize application.
 ******************************************************************************/
void app_init(void)
{
  /* Enable LCD without voltage boost */
  SegmentLCD_Init(false);

  CAPLESENSE_Init(false);

  /* Enable SysTick without interrupt, to count silently */
  SysTick_Counter_Init();

  /* Enable LCD frame counter and interrupt */
  SegmentLCD_FrameCounterEnable(true);

  /* Initialize game state defaults and serial protocol parser */
  DisplayEngine_Init();
  SerialProto_Init();

  SegmentLCD_BannerStart(8);

  SegmentLCD_RollingWriteStart(&msgGreeting);
}

/***************************************************************************//**
 * App ticking function.
 ******************************************************************************/
void app_process_action(void)
{
  SerialCommand_t cmd;
  bool hasSerialCmd = SerialProto_PollCommand(&cmd);
  bool sendUpdate = false;

  if (hasSerialCmd && cmd.type == SERIAL_CMD_QUERY) {
    sendUpdate = true;
  }

  // -------------------------- MENU SWITCH ------------------------------------
  switch(DuckHuntMenuPointer) {
    case MENU_WELCOME: // ---------------- MENU_WELCOME ------------------------

      SegmentLCD_RollingProcess();

      /* Advance Gecko blink only once per ~32 Hz LCD frame tick */
      if (SegmentLCD_ConsumeFrameTick()) {
          SegmentLCD_BannerProcess();
      }

      /* Handle serial configuration during welcome screen */
      if (hasSerialCmd && cmd.type == SERIAL_CMD_CONFIG) {
          DuckHuntDifficulty = cmd.arg1;
          DuckHuntMaxDucks = cmd.arg2;
          SerialProto_SendOk('C');
          sendUpdate = true;
      }

      /* Turn off EFM32 and Gecko only AFTER the one-time greeting finishes */
      if (!SegmentLCD_IsRolling()) {
          SegmentLCD_BannerStop();
          lastSliderDiff = -1;
          DuckHuntMenuPointer = MENU_SETDIFF;
          sendUpdate = true;
      }

      /* Ignore btn0 press */
      if(btn0) btn0 = false;

      if (btn1 || (hasSerialCmd && (cmd.type == SERIAL_CMD_START || cmd.type == SERIAL_CMD_MENU))) {
          if (hasSerialCmd && cmd.type == SERIAL_CMD_MENU) {
              SerialProto_SendOk('M');
          }
          btn1 = false;
          SegmentLCD_BannerStop();
          lastSliderDiff = -1;
          DuckHuntMenuPointer = MENU_SETDIFF;
          sendUpdate = true;
      }
      break;
    case MENU_SETDIFF: // ---------------- MENU_SETDIFF ------------------------

      if (SegmentLCD_ConsumeFrameTick()) {
          DisplayEngine_Difficulty();
          sliderPos = CAPLESENSE_getSliderPosition();
          if (sliderPos >= 0) {
              uint8_t newDiff = (uint8_t)((48 - sliderPos) / 10 + 1);
              if (newDiff < DIFF_EXTREME) {
                  newDiff = DIFF_EXTREME;
              } else if (newDiff > DIFF_ROOKIE) {
                  newDiff = DIFF_ROOKIE;
              }
              if ((int8_t)newDiff != lastSliderDiff) {
                  lastSliderDiff = (int8_t)newDiff;
                  if (newDiff != DuckHuntDifficulty) {
                      DuckHuntDifficulty = newDiff;
                      sendUpdate = true;
                  }
              }
          } else {
              lastSliderDiff = -1;
          }
          write_difficulty_label(DuckHuntDifficulty);
      }

      if (hasSerialCmd) {
          switch (cmd.type) {
            case SERIAL_CMD_LEFT:
              if (DuckHuntDifficulty < DIFF_ROOKIE) {
                  DuckHuntDifficulty++;
                  write_difficulty_label(DuckHuntDifficulty);
                  sendUpdate = true;
              }
              break;
            case SERIAL_CMD_RIGHT:
              if (DuckHuntDifficulty > DIFF_EXTREME) {
                  DuckHuntDifficulty--;
                  write_difficulty_label(DuckHuntDifficulty);
                  sendUpdate = true;
              }
              break;
            case SERIAL_CMD_CONFIG:
              DuckHuntDifficulty = cmd.arg1;
              DuckHuntMaxDucks = cmd.arg2;
              write_difficulty_label(DuckHuntDifficulty);
              SerialProto_SendOk('C');
              sendUpdate = true;
              break;
            case SERIAL_CMD_MENU:
              SerialProto_SendOk('M');
              sendUpdate = true;
              break;
            default:
              break;
          }
      }

      /* Ignore btn0 press */
      if(btn0) btn0 = false;

      if (btn1 || (hasSerialCmd && cmd.type == SERIAL_CMD_START)) {
          DuckHuntMenuPointer = MENU_INGAME;
          DisplayEngine_Init();
          DisplayEngine_SetDifficulty(DuckHuntDifficulty);
          lastSliderCol = -1;
          btn1 = false;
          sendUpdate = true;
      }
      break;
    case MENU_INGAME: // ------------------ MENU_INGAME ------------------------

      if (SegmentLCD_ConsumeFrameTick()) {
          sliderPos = CAPLESENSE_getSliderPosition();
          if (sliderPos >= 0) {
              uint8_t col = (uint8_t)(sliderPos / 7);
              if (col >= SEGMENT_LCD_NUM_OF_LOWER_CHARS) {
                  col = SEGMENT_LCD_NUM_OF_LOWER_CHARS - 1;
              }
              if ((int8_t)col != lastSliderCol) {
                  lastSliderCol = (int8_t)col;
                  DisplayEngine_SetHunterPos(col);
              }
          } else {
              lastSliderCol = -1;
          }
      }

      if (btn0) {
          DisplayEngine_TriggerShot();
          btn0 = false;
      }

      /* Ignore btn1 press */
      if(btn1) btn1 = false;

      if (hasSerialCmd) {
          switch (cmd.type) {
            case SERIAL_CMD_LEFT:
              DisplayEngine_MoveHunter(-1);
              break;
            case SERIAL_CMD_RIGHT:
              DisplayEngine_MoveHunter(1);
              break;
            case SERIAL_CMD_POS:
              DisplayEngine_SetHunterPos(cmd.arg1);
              break;
            case SERIAL_CMD_FIRE:
              DisplayEngine_TriggerShot();
              break;
            case SERIAL_CMD_CONFIG:
              SerialProto_SendErr("BAD_STATE");
              break;
            case SERIAL_CMD_MENU:
              DuckHuntMenuPointer = MENU_SETDIFF;
              SegmentLCD_AllOff();
              lastSliderDiff = -1;
              SerialProto_SendOk('M');
              sendUpdate = true;
              break;
            default:
              break;
          }
      }

      if (DuckHuntMenuPointer == MENU_INGAME) {
          DisplayEngine_ProcessTick();
          if (DisplayEngine_Render()) {
              sendUpdate = true;
          }

          if (DisplayEngine_IsDuckHidden() && DisplayEngine_GetDucksSpawned() < DuckHuntMaxDucks) {
              DisplayEngine_SpawnDuck(xorShift32_Rand() % 7);
          }

          if (DisplayEngine_IsDuckHidden() && DisplayEngine_GetDucksSpawned() >= DuckHuntMaxDucks) {
              DuckHuntMenuPointer = MENU_ENDGAME;
              SegmentLCD_RollingWriteStart(&msgEnd);
              for (uint8_t i = 0; i < 8; i++) {                                 // Cycling through the 8 circle segments and clearing them
                  SegmentLCD_ARing(i, 0);
              }
              SegmentLCD_Symbol(LCD_SYMBOL_PAD0, false);                        // Clearing padlock body
              SegmentLCD_Symbol(LCD_SYMBOL_PAD1, false);                        // Clearing padlock shackle
              sendUpdate = true;
          }
      }
      break;
    case MENU_ENDGAME: // ------------------ MENU_ENDGAME ----------------------

      SegmentLCD_RollingProcess();

      /* Ignore btn0 press */
      if(btn0) btn0 = false;

      if (hasSerialCmd && cmd.type == SERIAL_CMD_CONFIG) {
          DuckHuntDifficulty = cmd.arg1;
          DuckHuntMaxDucks = cmd.arg2;
          SerialProto_SendOk('C');
          sendUpdate = true;
      }

      /* Restart game */
      if (btn1 || (hasSerialCmd && (cmd.type == SERIAL_CMD_START || cmd.type == SERIAL_CMD_MENU))) {
          if (hasSerialCmd && cmd.type == SERIAL_CMD_MENU) {
              SerialProto_SendOk('M');
          }
          btn1 = false;
          SegmentLCD_AllOff();
          lastSliderDiff = -1;
          DuckHuntMenuPointer = MENU_SETDIFF;
          sendUpdate = true;
      }
      break;
  }
  // ------------------------ END MENU SWITCH ----------------------------------

  if (sendUpdate) {
    send_status_snapshot();
  }
}


/***************************************************************************//**
 * Button interrupt handling
 ******************************************************************************/

/**************************************************************************//**
  * @brief
  * Handles the button interrupt. Set a global flag for the action "PRESSED".
  * User clear the flag after the button action.
  *
  * Needs to be included:
  * @code{.c}
  * #include "sl_simple_button.h"
  * #include "sl_simple_button_instances.h"
  * @endcode
  *
  * Needs to be declared:
  * @code{.c}
  * static volatile bool btn0 = false;
  * static volatile bool btn1 = false;
  * @endcode
  *
  * Here is an example of how to use the button (a button action on pressing
  * the button ):
  * @code{.c}
  * if(btn0) {
  *   btn0 = false; // clears the flag
  *   // Add user code here what runs when the button is pressed.
  *   // For example: increment a variable that controls which function the
  *   // program want to run on the display or which menu are the program in.
  * }
  * @endcode
  *****************************************************************************/
void sl_button_on_change(const sl_button_t *handle) {
  if(sl_button_get_state(handle) == SL_SIMPLE_BUTTON_PRESSED) {
      if(handle == &sl_button_btn0) {
          btn0 = true;
      }
      if(handle == &sl_button_btn1) {
          btn1 = true;
      }
  }
}


/***************************************************************************//**
 * LED driver
 ******************************************************************************/

/**************************************************************************//**
  * @brief
  * The program uses the built in simple LED driver based on BSzF_gyak_1.pdf.
  *
  * Needs to be included:
  * @code{.c}
  * #include "sl_simple_led.h"
  * #include "sl_simple_led_instances.h"
  * @endcode
  *
  * It can be used with these functions for example:
  * @code{.c}
  * sl_led_turn_on(&sl_led_led0);
  * sl_led_turn_off(&sl_led_led0);
  * sl_led_toggle(&sl_led_led0);
  * @endcode
  *****************************************************************************/


/***************************************************************************//**
 * Xorshift rand function
 ******************************************************************************/

/**************************************************************************//**
  * @brief
  * The function implements a simple random function based on SysTick->VAL, and
  * the XORShift random generator.
  * @param uin32_t x: the returned pseudorandom number.
  *
  * Needs to be declared:
  * @code{.c}
  * uint32_t lastSystickVal = 0xA5A5A5A5; // A defalut non-null 32 bit value
  * for safety
  * @endcode
  *
  * Use the function like this:
  * @code{.c}
  * DisplayEngine_SpawnDuck(xorShift32_Rand() % 7);
  * @endcode
  *****************************************************************************/

uint32_t xorShift32_Rand(void) {
   uint32_t x = SysTick->VAL;
   x = x ^ lastSystickVal;
   x ^= x << 13;
   x ^= x >> 17;
   x ^= x << 5;
   lastSystickVal = x;
   return x;
}
