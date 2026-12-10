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
 * @brief Enum for game difficulty
 *****************************************************************************/
typedef enum {
  DIFF_ROOKIE   = 5,
  DIFF_EASY     = 4,
  DIFF_MEDIUM   = 3,
  DIFF_HARD     = 2,
  DIFF_EXTREME  = 1
} Difficulty_t;

/**************************************************************************//**
 * @brief Struct for storing game display data
 *****************************************************************************/
typedef struct {
  Difficulty_t  difficulty;
  uint8_t       hunterCol;
  uint8_t       duckCol;
  uint8_t       shotCol;
  ShotPhase_t   shotPhase;
  uint16_t      shotFrameTimer;
  uint16_t      shotFrameLength;
  DuckState_t   duckState;
  bool          duckVisable;
  uint8_t       duckLifetime;
  uint8_t       baseDuckLifetime;
  uint16_t      duckFrameTimer;
  uint8_t       blinkToggles;
  uint8_t       blinkTogglesRemaining;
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
  bool          padlockDirty;
  bool          padlockVisable;
  uint8_t       padlockBlinkTimer;
  uint8_t       padlockTogglesRemaining;
  volatile bool frameTickPending;
} DisplayData_t;


/**************************************************************************//**
 * @brief Struct for TODO
 *****************************************************************************/
typedef struct {
  uint8_t hunterCol;      // 0..6
  uint8_t duckCol;        // 0..6
  uint8_t duckState;      // 0=HIDDEN, 1=ACTIVE, 2=BLINKING
  uint8_t duckVisible;    // 0..1
  uint8_t shotCol;        // 0..6
  uint8_t shotPhase;      // 0=IDLE, 1=LOWER, 2=UPPER
  uint8_t cooldownSteps;  // 0..8
  uint8_t padlockVisible; // 0..1
  uint8_t ducksSpawned;   // 0..99
  uint8_t ducksShot;      // 0..99
} DisplaySnapshot_t;

/**************************************************************************//**
 * @brief Function to initialize the displayData structure, display and the LCD interrupt handling
 *****************************************************************************/
void DisplayEngine_Init(void);

/**************************************************************************//**
 * @brief Setter function used by LCD_IRQHandler() to signal a new tick
 *****************************************************************************/
void DisplayEngine_OnFrameTick();

/**************************************************************************//**
 * @brief Process a game tick
 *****************************************************************************/
void DisplayEngine_ProcessTick(void);

/**************************************************************************//**
 * @brief Render the current game state (call after DisplayEngine_ProcessTick() in the main loop)
 *****************************************************************************/
bool DisplayEngine_Render(void);

/**************************************************************************//**
 * @brief Function to change the position in which the Hunter is rendered
 *****************************************************************************/
void DisplayEngine_SetHunterPos(uint8_t col);

/**************************************************************************//**
 * @brief Trigger shot if cooldown is complete
 *****************************************************************************/
void DisplayEngine_TriggerShot(void);

/**************************************************************************//**
 * @brief Function to spawn a Duck
 * @param col The column to spawn the Duck in
 *****************************************************************************/
void DisplayEngine_SpawnDuck(uint8_t col);

/**************************************************************************//**
 * @brief Getter function for Duck hidden state
 *****************************************************************************/
bool DisplayEngine_IsDuckHidden(void);

/**************************************************************************//**
 * @brief Getter function for spawned Duck count
 *****************************************************************************/
uint8_t DisplayEngine_GetDucksSpawned(void);

/**************************************************************************//**
 * @brief Setter function for Duck difficulty
 * @param difficulty Difficulty level
 *****************************************************************************/
void DisplayEngine_SetDifficulty(Difficulty_t difficulty);

/**************************************************************************//**
 * @brief Render the difficulty chooser (call after DisplayEngine_ProcessTick() in the main loop)
 *****************************************************************************/
void DisplayEngine_Difficulty(void);

void DisplayEngine_MoveHunter(int8_t delta);
void DisplayEngine_GetSnapshot(DisplaySnapshot_t *out);

#endif /* DISPLAY_ENGINE_H_ */
