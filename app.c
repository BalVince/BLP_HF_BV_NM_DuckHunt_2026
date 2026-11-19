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
 *
 * Author:      NASZALY Gabor <naszaly@mit.bme.hu>
 ******************************************************************************/


/***************************************************************************//**
 * Includes
 ******************************************************************************/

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


volatile uint32_t msTicks; /* counts 1ms timeTicks */
int sliderPos;
int sliderDownsc = 0, sliderDownscOld = 0;

/*
 * Button interrupt variables
 */
static volatile bool btn0 = false;
static volatile bool btn1 = false;

/***************************************************************************//**
 * Function definitions
 ******************************************************************************/

/* Reusable message "instances" */
static const RollingText_t msgGreeting = {
  .text = "DUCK HUNT",
  .displayFrames = 7,
  .blankFrames = 1,
  .loop = false
};

static const RollingText_t testPattern = {
  .text = "0123456789ABCDEFGHIJKLMNOPQRSTVWXYZ",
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

  /* Enable LCD frame counter and interrupt */
  SegmentLCD_FrameCounterEnable(true);

  SegmentLCD_BannerStart(8);

  SegmentLCD_RollingWriteStart(&msgGreeting);
}


/***************************************************************************//**
 * App ticking function.
 ******************************************************************************/
void app_process_action(void)
{
  SegmentLCD_RollingProcess();

  /* Advance Gecko blink only once per ~32 Hz LCD frame tick */
  if (SegmentLCD_ConsumeFrameTick()) {
      SegmentLCD_BannerProcess();
  }

  /* Turn off EFM32 and Gecko only AFTER the one-time greeting finishes */
  if (!SegmentLCD_IsRolling()) {
      SegmentLCD_BannerStop();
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
