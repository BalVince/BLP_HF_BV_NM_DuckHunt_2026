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
#include <stddef.h>

static DisplayData_t displayData;
SegmentLCD_UpperCharSegments_TypeDef upperBuf[4];                               // upperBuf[0] is the rightmost digit
SegmentLCD_LowerCharSegments_TypeDef lowerBuf[7];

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

/**************************************************************************//**
 * @brief Getter function for duck hidden state
 *****************************************************************************/
bool DisplayEngine_IsDuckHidden(void) {
  return displayData.duckState == DUCK_HIDDEN;
}

/**************************************************************************//**
 * @brief Getter function for spawned duck count
 *****************************************************************************/
uint8_t DisplayEngine_GetDucksSpawned(void) {
  return displayData.ducksSpawned;
}

/**************************************************************************//**
 * @brief Function to initialize the displayData structure, display and the LCD interrupt handling
 *****************************************************************************/
void DisplayEngine_Init(void) {
   displayData.difficulty             = DIFF_ROOKIE;
   displayData.hunterCol              = 3;
   displayData.duckCol                = 0;
   displayData.shotCol                = 0;
   displayData.shotPhase              = SHOT_IDLE;
   displayData.shotFrameTimer         = 0;
   displayData.shotFrameLength        = 3;
   displayData.duckState              = DUCK_HIDDEN;
   displayData.duckVisable            = false;
   displayData.duckLifetime           = 20;
   displayData.baseDuckLifetime       = 20;
   displayData.duckFrameTimer         = 0;
   displayData.blinkTogglesRemaining  = 0;
   displayData.blinkToggles           = 6;
   displayData.blinkFrameLength       = 3;
   displayData.cooldownSteps          = 8;
   displayData.cooldownLength         = 8;
   displayData.cooldownFrameTimer     = 1;                                      // Preventing underflow
   displayData.cooldownFrameLength    = 3;
   displayData.ducksSpawned           = 0;
   displayData.ducksShot              = 0;
   displayData.lowerDirty             = true;
   displayData.ringDirty              = true;
   displayData.scoreDirty             = true;
   displayData.padlockDirty           = true;
   displayData.padlockVisable         = false;
   displayData.padlockBlinkTimer      = 0;
   displayData.padlockTogglesRemaining= 0;
   displayData.frameTickPending       = false;

   /* Turning the upper ":" symbol on */
   SegmentLCD_Symbol(LCD_SYMBOL_COL10, true);

   SegmentLCD_FrameCounterEnable(true);
}

/**************************************************************************//**
 * @brief Function to change the position in which the Hunter is rendered
 * @param col The Huters new position (0..6)
 *****************************************************************************/
void DisplayEngine_SetHunterPos(uint8_t col) {
  if (6 < col) {
      col = 6;
  }

  if (displayData.hunterCol != col) {
      displayData.hunterCol = col;
      displayData.lowerDirty = true;
  }
}

/**************************************************************************//**
 * @brief Trigger shot if cooldown is complete
 *****************************************************************************/
void DisplayEngine_TriggerShot(void) {
  /* Flashing the padlock icon if the shot isn't ready yet */
  if (displayData.cooldownSteps < 8 || displayData.shotPhase != SHOT_IDLE) {
      displayData.padlockVisable = true;
      displayData.padlockTogglesRemaining = 6;
      displayData.padlockBlinkTimer = 3;
      displayData.padlockDirty = true;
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

/**************************************************************************//**
 * @brief Function to spawn a Duck
 * @param col The column to spawn the Duck in (0..6)
 * @param lifetimeFrames The game frames the Duck will be shown on display.
 *****************************************************************************/
void DisplayEngine_SpawnDuck(uint8_t col) {
  if (6 < col) {
      col = 6;
  }

  displayData.ducksSpawned++;
  displayData.duckCol = col;
  displayData.duckState = DUCK_ACTIVE;
  displayData.duckVisable = true;
  displayData.duckFrameTimer = displayData.baseDuckLifetime * displayData.difficulty;
  displayData.lowerDirty = true;
  displayData.scoreDirty = true;
}

/**************************************************************************//**
 * @brief Process a game tick
 *****************************************************************************/
void DisplayEngine_ProcessTick(void) {
if (!displayData.frameTickPending) {                                            // Returning if there isn't a new game tick
      return;
  }

  displayData.frameTickPending = false;                                         // Resetting the game tick flag

  /* Setting new shot state and position */
  if (displayData.shotPhase != SHOT_IDLE) {
      if (0 < displayData.shotFrameTimer){
          displayData.shotFrameTimer--;
      }

      /* Updating Shot*/
      if (displayData.shotFrameTimer == 0) {
          switch (displayData.shotPhase) {
              case SHOT_LOWER:
                displayData.shotPhase = SHOT_UPPER;
                displayData.shotFrameTimer = displayData.shotFrameLength;
                displayData.lowerDirty = true;
                break;
              case SHOT_UPPER:
                /* Evaluating if the shot hit the duck */
                if (displayData.duckState == DUCK_ACTIVE && displayData.shotCol == displayData.duckCol) {
                    displayData.ducksShot++;
                    displayData.duckState = DUCK_BLINKING;
                    displayData.blinkTogglesRemaining = displayData.blinkToggles;
                    displayData.duckFrameTimer = displayData.blinkFrameLength;  // Start first blink after blinkFrameLength frames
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

  /* Updating duck*/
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
          displayData.duckFrameTimer = displayData.blinkFrameLength;            // Next blink in blinkFrameLength frames
          displayData.lowerDirty = true;
      }
      if (displayData.blinkTogglesRemaining == 0) {
          displayData.duckState = DUCK_HIDDEN;
      }
      break;
    default:
      break;
  }

  /* Updating cooldown */
  if (displayData.cooldownSteps < displayData.cooldownLength) {
      displayData.cooldownFrameTimer--;

      if (displayData.cooldownFrameTimer == 0) {
          displayData.cooldownSteps++;
          displayData.cooldownFrameTimer = displayData.cooldownFrameLength;
          displayData.ringDirty = true;
      }
  }

  /* Updating padlock */
  if (0 < displayData.padlockTogglesRemaining) {
      displayData.padlockBlinkTimer--;
      if (displayData.padlockBlinkTimer == 0) {
          displayData.padlockVisable = !displayData.padlockVisable;
          displayData.padlockTogglesRemaining--;
          displayData.padlockBlinkTimer = 3;
          displayData.padlockDirty = true;
      }
  }
  if (displayData.padlockTogglesRemaining == 0) {
      displayData.padlockVisable = false;
  }

}

/**************************************************************************//**
 * @brief Render the current game state (call after DisplayEngine_ProcessTick() in the main loop)
 *****************************************************************************/
bool DisplayEngine_Render(void) {
  bool changed = displayData.lowerDirty
              || displayData.ringDirty
              || displayData.scoreDirty
              || displayData.padlockDirty;

  if (!changed) {
    return false;
  }

  int i = 0;

  /* Render gamefield */
  if (displayData.lowerDirty) {
      /* resetting temporary display buffer array */
      for (i = 0; i < 7; i++) {
          lowerBuf[i].raw = 0;
      }

      /* Setting the new display data in the temporary buffer */
      lowerBuf[displayData.hunterCol].d = 1;                                    // Bottom segment: Hunter
      if (displayData.duckState != DUCK_HIDDEN && displayData.duckVisable) {
          lowerBuf[displayData.duckCol].a = 1;                                  // Top segment: Duck
      }
      switch (displayData.shotPhase) {
        case SHOT_LOWER:
          lowerBuf[displayData.shotCol].p = 1;                                  // Lower vertical segment: Shot
          break;
        case SHOT_UPPER:
          lowerBuf[displayData.shotCol].j = 1;                                  // Upper vertical segment: Shot
          break;
        default:
          break;
      }

      SegmentLCD_LowerSegments(lowerBuf);
      displayData.lowerDirty = false;
  }

  /* Render cooldown ring */
  if (displayData.ringDirty) {
      for (i = 0; i < 8; i++) {                                                 // Cycling through the 8 circle segments and setting them
        SegmentLCD_ARing(i, i < displayData.cooldownSteps);
      }
      displayData.ringDirty = false;
  }

  /* Render scores */
  if (displayData.scoreDirty) {
      /* Writing new score to temporary buffer */
      upperBuf[0].raw = Segment_Numbers[displayData.ducksShot % 10];
      upperBuf[1].raw = Segment_Numbers[displayData.ducksShot / 10];
      upperBuf[2].raw = Segment_Numbers[displayData.ducksSpawned % 10];
      upperBuf[3].raw = Segment_Numbers[displayData.ducksSpawned / 10];

      SegmentLCD_UpperSegments(upperBuf);

      displayData.scoreDirty = false;
  }

  /* Render padlock */
  if (displayData.padlockDirty) {
      SegmentLCD_Symbol(LCD_SYMBOL_PAD0, displayData.padlockVisable);           // Setting padlock body
      SegmentLCD_Symbol(LCD_SYMBOL_PAD1, displayData.padlockVisable);           // Setting padlock shackle
      displayData.padlockDirty = false;
  }

  return true;
}

/**************************************************************************//**
 * @brief Setter function used by LCD_IRQHandler() to signal a new tick
 *****************************************************************************/
void DisplayEngine_OnFrameTick(void) {
  displayData.frameTickPending = true;
}

/**************************************************************************//**
 * @brief Setter function for Duck difficulty
 * @param difficulty Difficulty level
 *****************************************************************************/
void DisplayEngine_SetDifficulty(Difficulty_t difficulty) {
  displayData.difficulty = difficulty;
  if (displayData.difficulty < DIFF_EXTREME) {                                  // DIFF_EXTREME is the lowest value
      displayData.difficulty = DIFF_EXTREME;
  }
  if (DIFF_ROOKIE < displayData.difficulty) {                                 // DIFF_ROOKIE is the highest value
      displayData.difficulty = DIFF_ROOKIE;
  }
}


/**************************************************************************//**
 * @brief Render the difficulty chooser (call after DisplayEngine_ProcessTick() in the main loop)
 * @param The pointer of the currently selected difficulty
 *****************************************************************************/
void DisplayEngine_Difficulty(void) {
      /* Render upper display */
      /* Writing text to temporary buffer */
      upperBuf[0].raw = Segment_Numbers[15]; // d
      upperBuf[1].raw = Segment_Numbers[15]; // I
      upperBuf[2].raw = Segment_Numbers[1]; // F
      upperBuf[3].raw = Segment_Numbers[13]; // F

      SegmentLCD_UpperSegments(upperBuf);
}


/**************************************************************************//**
 * @brief TODO
 * @param TODO
 *****************************************************************************/
void DisplayEngine_MoveHunter(int8_t delta) {
  int16_t nextCol = (int16_t)displayData.hunterCol + delta;

  if (nextCol < 0) {
    nextCol = 0;
  } else if (nextCol >= SEGMENT_LCD_NUM_OF_LOWER_CHARS) {
    nextCol = SEGMENT_LCD_NUM_OF_LOWER_CHARS - 1;
  }

  DisplayEngine_SetHunterPos((uint8_t)nextCol);
}

/**************************************************************************//**
 * @brief TODO
 * @param TODO
 *****************************************************************************/
void DisplayEngine_GetSnapshot(DisplaySnapshot_t *out) {
  if (out == NULL) {
    return;
  }

  out->hunterCol      = displayData.hunterCol;
  out->duckCol        = displayData.duckCol;
  out->duckState      = (uint8_t)displayData.duckState;
  out->duckVisible    = displayData.duckVisable ? 1U : 0U;
  out->shotCol        = displayData.shotCol;
  out->shotPhase      = (uint8_t)displayData.shotPhase;
  out->cooldownSteps  = displayData.cooldownSteps;
  out->padlockVisible = displayData.padlockVisable ? 1U : 0U;
  out->ducksSpawned   = displayData.ducksSpawned;
  out->ducksShot      = displayData.ducksShot;
}
