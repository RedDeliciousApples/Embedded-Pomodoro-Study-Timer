/*
 * ws2812b.h
 *
 *  Created on: Nov 12, 2026
 *      Author: christian
 */

#ifndef INC_WS2812B_H_
#define INC_WS2812B_H_

#define SYSCLK 16000000
#define NUM_LEDS 3
#define BINARY_LOW_CCR1 6
#define BINARY_HIGH_CCR1 13

void sysclk_init(void);
void timer_init(void);
void pa0_init(void);
void dma_init(void);
void write_LED_strip(void);
void set_GRB_color(uint32_t led, uint8_t green, uint8_t red, uint8_t blue);
void init_PWM_DMA(void);
void clear_LEDS(void);
void write_sequence1(void);
void write_sequence2(void);


#endif /* INC_WS2812B_H_ */
