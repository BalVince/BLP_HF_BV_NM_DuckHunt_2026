/*
 * segmentlcd_own.h
 *
 *  Created on: 2026. nov. 17.
 *      Author: Vince
 */

#ifndef SEGMENTLCD_OWN_H_
#define SEGMENTLCD_OWN_H_

#include <stdbool.h>
#include <stdint.h>

/**************************************************************************//**
 * @brief Struct for RollingText instance
 *****************************************************************************/
typedef struct {
  const char  *text;
  uint32_t    displayFrames;                                                    // The LCD framerate is ~32 Hz
  uint32_t    blankFrames;
  bool        loop;
} RollingText_t;

/**************************************************************************//**
 * @brief Start rolling text using a RollingText_t configuration struct
 * @param msg Pointer to RollingText_t configuration instance
 * @warning Max text length of 242 chars!
 *****************************************************************************/
void SegmentLCD_RollingWriteStart(const RollingText_t *msg);

/**************************************************************************//**
 * @brief Advance the rolling text state machine (call in main loop)
 *****************************************************************************/
void SegmentLCD_RollingProcess(void);

/**************************************************************************//**
 * @brief Stop rolling text and disable the LCD Frame Counter interrupt
 *****************************************************************************/
void SegmentLCD_RollingStop(void);

/**************************************************************************//**
 * @brief Function for checking if the rolling write is currently running or in idle
 *****************************************************************************/
bool SegmentLCD_IsRolling(void);

/**************************************************************************//**
 * @brief Getter function for s_appFrameTick, also does a reset on the flag if true
 *****************************************************************************/
bool SegmentLCD_ConsumeFrameTick(void);

/**************************************************************************//**
 * @brief Function to enable/disable LCD frame counter and interrupt
 *****************************************************************************/
void SegmentLCD_FrameCounterEnable(bool enable);

/**************************************************************************//**
 * @brief Function to enable EFM32 banner and flashing Gecko
 * @warning When used simultaneously with RollingWrtie to sync the Geckos flashing interval with teh text blinkrFames must equal displayFrames + blankFrames
 *****************************************************************************/
void SegmentLCD_BannerStart(uint32_t blinkFrames);

/**************************************************************************//**
 * @brief Advance the Gecko flashing step
 *****************************************************************************/
void SegmentLCD_BannerProcess(void);

/**************************************************************************//**
 * @brief Function to disable EFM32 banner and flashing Gecko
 *****************************************************************************/
void SegmentLCD_BannerStop(void);

/**************************************************************************//**
 * @brief Function to enable/disable LCD frame counter and interrupt
 *****************************************************************************/
void SegmentLCD_FrameCounterEnable(bool enable);


#endif /* SEGMENTLCD_OWN_H_ */
