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
  uint32_t    displayFrames;
  uint32_t    blankFrames;
  bool        loop;
} RollingText_t;

void SegmentLCD_RollingWriteStart(const RollingText_t *msg);
void SegmentLCD_RollingProcess(void);
void SegmentLCD_RollingStop(void);
bool SegmentLCD_IsRolling(void);

//void SegmentLCD_RollingWrite(const char *string, uint32_t delay);

#endif /* SEGMENTLCD_OWN_H_ */
