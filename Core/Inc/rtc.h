/*
 * rtc.h
 *
 *  Created on: Nov 19, 2026
 *      Author: christian
 */

#ifndef INC_RTC_H_
#define INC_RTC_H_

#include <stdint.h>
#include "stm32l476xx.h"
extern volatile uint32_t rtc_event_count;
extern volatile uint32_t write_val;

int init_rtc(uint32_t seconds);
void RTC_WKUP_IRQHandler();



#endif /* INC_RTC_H_ */
