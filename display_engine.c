/*
 * display_engine.c
 *
 *  Created on: 2026. nov. 18.
 *      Author: Vince
 */

#include "display_engine.h"
#include "segmentlcd_individual.h"
#include "segmentlcd.h"
#include "em_lcd.h"

static DisplayData_t displayData;
SegmentLCD_UpperCharSegments_TypeDef upperBuf[4];
SegmentLCD_LowerCharSegments_TypeDef lowerBuf[7];                               // TODO: Initialize this with .raw = 0

/**************************************************************************//**
 * @brief Defines highlighted segments for the numeric display
 *****************************************************************************/
static const uint16_t Segment_Numbers[] = {
  0x003f, /* 0 */
  0x0006, /* 1 */
  0x005b, /* 2 */
  0x004f, /* 3 */
  0x0066, /* 4 */
  0x006d, /* 5 */
  0x007d, /* 6 */
  0x0007, /* 7 */
  0x007f, /* 8 */
  0x006f, /* 9 */
  0x0077, /* A */
  0x007c, /* b */
  0x0039, /* C */
  0x005e, /* d */
  0x0079, /* E */
  0x0071, /* F */
  0x0040  /* - */
};

bool DisplayEngine_IsDuckHidden(void) {
  return displayData.duckState == DUCK_HIDDEN;
}

uint8_t DisplayEngine_GetDucksSpawned(void) {
  return displayData.ducksSpawned;
}

void DisplayEngine_Init(void) {
   displayData.hunterCol              = 3;
   displayData.duckCol                = 0;
   displayData.shotCol                = 0;
   displayData.shotPhase              = SHOT_IDLE;
   displayData.shotFrameTimer         = 0;
   displayData.shotFrameLength        = 3;
   displayData.duckState              = DUCK_HIDDEN;
   displayData.duckVisable            = false;
   displayData.duckFrameTimer         = 0;
   displayData.blinkTogglesRemaining  = 0;
   displayData.blinkToggles           = 6;
   displayData.blinkFrameLength       = 3;
   displayData.cooldownSteps          = 8;
   displayData.cooldownLength         = 8;
   displayData.cooldownFrameTimer     = 0;
   displayData.cooldownFrameLength    = 3;
   displayData.ducksSpawned           = 0;
   displayData.ducksShot              = 0;
   displayData.lowerDirty             = true;
   displayData.ringDirty              = true;
   displayData.scoreDirty             = true;
   displayData.frameTickPending       = false;

   /* Turning the upper ":" symbol on */
   SegmentLCD_Symbol(LCD_SYMBOL_COL10, true);

   /* Configure the LCD Frame Counter to generate a 1-frame (~32 Hz) interrupt */
     LCD_FrameCountInit_TypeDef fcInit = {
       .enable   = true,
       .top      = 0,
       .prescale = lcdFCPrescDiv1
     };
     LCD_FrameCountInit(&fcInit);

     /* Clear any stale flag and enable the Frame Counter interrupt in the LCD and NVIC */
     LCD_IntClear(LCD_IF_FC);
     LCD_IntEnable(LCD_IF_FC);
     NVIC_ClearPendingIRQ(LCD_IRQn);
     NVIC_EnableIRQ(LCD_IRQn);
}

void DisplayEngine_SetHunterPos(uint8_t col) {
  if (6 < col) {
      col = 6;
  }

  if (displayData.hunterCol != col) {
      displayData.hunterCol = col;
      displayData.lowerDirty = true;
  }
}

void DisplayEngine_TriggerShot(void) {
  if (displayData.cooldownSteps != 8 || displayData.shotPhase != SHOT_IDLE) {
      return;
  }

  displayData.shotCol = displayData.hunterCol;
  displayData.shotPhase = SHOT_LOWER;
  displayData.shotFrameTimer = displayData.shotFrameLength;
  displayData.cooldownSteps = 0;
  displayData.cooldownFrameTimer = displayData.cooldownFrameLength;
  displayData.lowerDirty = true;
  displayData.ringDirty = true;
}

void DisplayEngine_SpawnDuck(uint8_t col, uint16_t lifetimeFrames) {
  if (6 < col) {
      col = 6;
  }

  displayData.ducksSpawned++;
  displayData.duckCol = col;
  displayData.duckState = DUCK_ACTIVE;
  displayData.duckVisable = true;
  displayData.duckFrameTimer = lifetimeFrames;
  displayData.lowerDirty = true;
  displayData.scoreDirty = true;
}

/**************************************************************************//**
 * @brief Process a game tick
 *****************************************************************************/
void DisplayEngine_ProcessTick(void) {
  if (!displayData.frameTickPending) {                                                      // TODO: figure out LCD_IRQHandler() exact position and working with both DisplayEngine_ProcessTick() and SegmentLCD_RollingProcess()
      return;
  }

  displayData.frameTickPending = false;

  if (displayData.shotPhase != SHOT_IDLE) {
      if (0 < displayData.shotFrameTimer){
          displayData.shotFrameTimer--;
      }
      if (displayData.shotFrameTimer == 0) {
          switch (displayData.shotPhase) {
              case SHOT_LOWER:
                displayData.shotPhase = SHOT_UPPER;
                displayData.shotFrameTimer = displayData.shotFrameLength;
                displayData.lowerDirty = true;
                break;

              case SHOT_UPPER:
                if (displayData.duckState == DUCK_ACTIVE && displayData.shotCol == displayData.duckCol) {
                    displayData.ducksShot++;
                    displayData.duckState = DUCK_BLINKING;
                    displayData.blinkTogglesRemaining = displayData.blinkToggles;
                    displayData.duckFrameTimer = displayData.blinkFrameLength; // Start first blink after blinkFrameLength frames
                    displayData.scoreDirty = true;
                }
                displayData.shotPhase = SHOT_IDLE;
                displayData.lowerDirty = true;
                break;

              default:
                break;
            }
      }
  }

  switch (displayData.duckState) {
    case DUCK_ACTIVE:
      displayData.duckFrameTimer--;
      if (displayData.duckFrameTimer == 0) {
          displayData.duckState = DUCK_HIDDEN;
          displayData.duckVisable = false;
          displayData.lowerDirty = true;
      }
      break;

    case DUCK_BLINKING:
      displayData.duckFrameTimer--;
      if (displayData.duckFrameTimer == 0) {
          displayData.duckVisable = !displayData.duckVisable;
          displayData.blinkTogglesRemaining--;
          displayData.duckFrameTimer = displayData.blinkFrameLength; // Next blink in blinkFrameLength frames
          displayData.lowerDirty = true;
      }
      if (displayData.blinkTogglesRemaining == 0) {
          displayData.duckState = DUCK_HIDDEN;
      }
      break;
    default:
      break;
  }

  if (displayData.cooldownSteps < displayData.cooldownLength) {
      displayData.cooldownFrameTimer--;

      if (displayData.cooldownFrameTimer == 0) {
          displayData.cooldownSteps++;
          displayData.cooldownFrameTimer = displayData.cooldownFrameLength;
          displayData.ringDirty = true;
      }
  }

}

/**************************************************************************//**
 * @brief Render the current game state (call after DisplayEngine_ProcessTick() in the main loop)
 *****************************************************************************/
void DisplayEngine_Render(void) {
  int i = 0;

  if (displayData.lowerDirty) {
      /* resetting lowerBuf array */
      for (i = 0; i < 7; i++) {
          lowerBuf[i].raw = 0;
      }

      lowerBuf[displayData.hunterCol].d = 1;
      if (displayData.duckState != DUCK_HIDDEN && displayData.duckVisable) {
          lowerBuf[displayData.duckCol].a = 1;
      }
      switch (displayData.shotPhase) {
        case SHOT_LOWER:
          lowerBuf[displayData.shotCol].p = 1;
          break;
        case SHOT_UPPER:
          lowerBuf[displayData.shotCol].j = 1;
          break;
        default:
          break;
      }

      SegmentLCD_LowerSegments(lowerBuf);
      displayData.lowerDirty = false;
  }

  if (displayData.ringDirty) {
      for (i = 0; i < 8; i++) {
        SegmentLCD_ARing(i, i < displayData.cooldownSteps);
      }
      displayData.ringDirty = false;
  }

  if (displayData.scoreDirty) {
      upperBuf[0].raw = Segment_Numbers[displayData.ducksShot % 10];
      upperBuf[1].raw = Segment_Numbers[displayData.ducksShot / 10];
      upperBuf[2].raw = Segment_Numbers[displayData.ducksSpawned % 10];
      upperBuf[3].raw = Segment_Numbers[displayData.ducksSpawned / 10];

      SegmentLCD_UpperSegments(upperBuf);

      displayData.scoreDirty = false;
  }
}

void DisplayEngine_OnFrameTick(void) {
  displayData.frameTickPending = true;
}
