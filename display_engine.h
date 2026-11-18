/*
 * display_engine.h
 *
 *  Created on: 2026. nov. 18.
 *      Author: Vince
 */

#ifndef DISPLAY_ENGINE_H_
#define DISPLAY_ENGINE_H_

#include <stdbool.h>
#include <stdint.h>

/**************************************************************************//**
 * @brief Enum for shot phase
 *****************************************************************************/
typedef enum {
  SHOT_IDLE,
  SHOT_LOWER,
  SHOT_UPPER
} ShotPhase_t;

/**************************************************************************//**
 * @brief Enum for duck state
 *****************************************************************************/
typedef enum {
  DUCK_HIDDEN,
  DUCK_ACTIVE,
  DUCK_BLINKING
} DuckState_t;

/**************************************************************************//**
 * @brief Struct for game display
 *****************************************************************************/
typedef struct {
  uint8_t       hunterCol;
  uint8_t       duckCol;
  uint8_t       shotCol;
  ShotPhase_t   shotPhase;
  uint16_t       shotFrameTimer;
  uint8_t       shotFrameLength;
  DuckState_t   duckState;
  bool          duckVisable;
  uint8_t       duckFrameTimer;
  uint8_t       blinkTogglesRemaining;
  uint8_t       blinkToggles;
  uint8_t       blinkFrameLength;
  uint8_t       cooldownSteps;
  uint8_t       cooldownLength;
  uint8_t       cooldownFrameTimer;
  uint8_t       cooldownFrameLength;
  uint8_t       ducksSpawned;
  uint8_t       ducksShot;
  bool          lowerDirty;
  bool          ringDirty;
  bool          scoreDirty;
  volatile bool frameTickPending;
} DisplayData_t;

void DisplayEngine_Init(void);
void DisplayEngine_OnFrameTick();
void DisplayEngine_ProcessTick(void);
void DisplayEngine_Render(void);
void DisplayEngine_SetHunterPos(uint8_t col);
void DisplayEngine_TriggerShot(void);
void DisplayEngine_SpawnDuck(uint8_t col, uint16_t lifetimeFrames);
bool DisplayEngine_IsDuckHidden(void);
uint8_t DisplayEngine_GetDucksSpawned(void);

#endif /* DISPLAY_ENGINE_H_ */
