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

void SegmentLCD_RollingWriteStart(const char *string, uint32_t displayFrames, uint32_t blankFrames);
void SegmentLCD_RollingProcess(void);
void SegmentLCD_IsRolling(void);

//void SegmentLCD_RollingWrite(const char *string, uint32_t delay);

#endif /* SEGMENTLCD_OWN_H_ */
