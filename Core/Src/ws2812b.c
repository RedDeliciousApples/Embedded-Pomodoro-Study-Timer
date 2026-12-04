#include "main.h"
#include "stm32l476xx.h"
#include <math.h>
#include <stdbool.h>
#include "ws2812b.h"

uint32_t pwm_values[NUM_LEDS * 24 + 1];

void sysclk_init()
{
	static int configured = 0;

	// Reconfiguring MSIRANGE while the MSI is the system clock briefly stalls
	// SYSCLK. Doing it on every LED update corrupted the last bytes of any
	// UART message being sent at the same time, so only do it once.
	if (configured)
	{
		return;
	}

	// MSI as system clock (16 MHz source)
	RCC->CFGR &= ~(3 << 0);	// select MSI as sysclk
	RCC->CR |= (1 << 3); //msi range selected by RCC->CR msirange
	RCC->CR &= ~(15 << 4); //clear range
	RCC->CR |= (8 << 4); //set to 16 mhz

	// Wait until the new range is active
	while (!(RCC->CR & RCC_CR_MSIRDY))
	{
	}

	configured = 1;
}

void timer_init()
{
	// Enable TIM2 clock
	RCC->APB1ENR1 |= RCC_APB1ENR1_TIM2EN;

	// Reset Counter
	TIM2->CR1 &= ~(1 << 0);
	TIM2->CNT = 0;
	TIM2->SR &= ~(1 << 0);
	TIM2->SR &= ~(1 << 1);

	// Timer Config
	TIM2->PSC = 0;
	TIM2->ARR = 19;
	TIM2->CCR1 = 6; // for outputting a binary 0

	// Other
	TIM2->CCMR1 |= (1 << 3);	// 1 for OC1PE
	TIM2->CCMR1 |= (6 << 4);	// 0110: PWM mode 1 for OC1M[2:0]

	//Capture/Compare enable register (set CC1E)
	TIM2->CCER |= (1 << 0);

	// Enable interrupts (some not needed because we're using DMA instead of interrupt handler)
	//	TIM2->DIER |= (1 << 0);
	//  TIM2->DIER |= (1 << 1);
	//	NVIC->ISER[0] |= (1 << 28);

	// Generate software update event
	TIM2->EGR |= (1 << 0);

	// Enable timer
	//TIM2->CR1 |= (1 << 0);
}

void pa0_init()
{
	// Clock for GPIOA
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;

	// Make PA0 low before enabling GPIO output
	GPIOA->BSRR = (1 << 16);

	// PA0 as GPIO output
	GPIOA->MODER &= ~(3 << 0 * 2);
	GPIOA->MODER |= (1 << 0 * 2);

	// Alternate function selection PA0 AF1
	GPIOA->AFR[0] &= ~(15 << 0 * 4);
	GPIOA->AFR[0] |= (1 << 0 * 4);
}

void dma_init()
{
	// Enable DMA1 clock
	RCC->AHB1ENR |= (1 << 0);

	// Disable DMA channel 2
	DMA1_Channel2->CCR &= ~(1 << 0);

	// We use TIM2_UP because of UIF DMAs
	// Channel 2, Request 4 (TIM2_UP)
	DMA1_CSELR->CSELR &= ~(15 << 4);
	DMA1_CSELR->CSELR |= (4 << 4);

	// Specify that the peripheral register address is that of CCR1
	DMA1_Channel2->CPAR = (uint32_t) &(TIM2->CCR1);

	// Specify that the memory address to transfer from is that of our array of PWM values
	DMA1_Channel2->CMAR = (uint32_t) &(pwm_values[0]);

	// Specify how many transfers to perform
	DMA1_Channel2->CNDTR = NUM_LEDS * 24 + 1;

	// Memory to peripheral
	DMA1_Channel2->CCR |= (1 << 4);

	// Increment memory
	DMA1_Channel2->CCR |= (1 << 7);

	// Fixed peripheral address
	DMA1_Channel2->CCR &= ~(1 << 6);

	// 32-bit memory transfer size
	DMA1_Channel2->CCR &= ~(3 << 10);
	DMA1_Channel2->CCR |= (2 << 10);

	// 32-bit peripheral transfer size
	DMA1_Channel2->CCR &= ~(3 << 8);
	DMA1_Channel2->CCR |= (2 << 8);

	// Normal mode (no wrap over)
	DMA1_Channel2->CCR &= ~(1 << 5);

	// Low priority
	DMA1_Channel2->CCR &= ~(3 << 12);
	DMA1_Channel2->CCR |= (0 << 12);

	// Peripheral triggered DMA
	DMA1_Channel2->CCR &= ~(1 << 14);

	// Transfer complete interrupt disable (testing, maybe use permanently too)
	DMA1_Channel2->CCR &= ~(1 << 1);


	// Clear pending DMA flags
	DMA1->IFCR = DMA_IFCR_CGIF2; // clear all channel 2 flags
}

void write_LED_strip()
{
	TIM2->CR1 &= ~(1 << 0); // stop timer
	TIM2->DIER &= ~(1 << 9); // disable DMA requests (CC)
	TIM2->DIER &= ~(1 << 8);  // Update DMA requests disabled

	DMA1_Channel2->CCR &= ~(1 << 0); // disable DMA channel 2
	DMA1->IFCR = DMA_IFCR_CGIF2; // clear all channel 2 flags

	TIM2->CCR1 = 0; // load dummy 0 (for clean initial transmission)
	TIM2->EGR |= (1 << 0); // generate software update event so dummy bit is active (no DMA yet)

	TIM2->CCR1 = pwm_values[0]; // pre-load actual first bit to transmit

	TIM2->SR &= ~(1 << 1); // clear CC1IF flag if present
	TIM2->SR &= ~(1 << 0); // clear UIF flag if present
	TIM2->CNT = 0;

	DMA1_Channel2->CMAR = (uint32_t)&(pwm_values[1]); // CMAR points to second duty-cycle value (1st has been pre-loaded)
	DMA1_Channel2->CNDTR = NUM_LEDS * 24;	// transfers left to perform
	DMA1_Channel2->CCR |= (1 << 0); // enable DMA channel 2
	TIM2->DIER |= (1 << 8);  // enable update DMA requests (DMA is requested when timer overflows)

	// Switch PA0 from GPIO output to AF1
	GPIOA->MODER &= ~(3 << 0);
	GPIOA->MODER |=  (2 << 0);

	TIM2->CR1 |= (1 << 0); // enable timer!

	// Timer should now begin generating PWM sequence with DMA transfers

	// Wait until DMA finishes all transfers
	while (!(DMA1->ISR & DMA_ISR_TCIF2))
	{
		if(DMA1->ISR & DMA_ISR_TEIF2)
		{
			while(1)
			{
				// transfer error
			}
		}
	}

	TIM2->SR &= ~TIM_SR_UIF;

	// Code to let the last CCR1 = 0 to be active
	while(!(TIM2->SR & TIM_SR_UIF))
	{
		// wait for when it's truly done (last PWM completes)
	}

	// Stop further DMA requests
	TIM2->DIER &= ~TIM_DIER_UDE;

	// Disable DMA channel
	DMA1_Channel2->CCR &= ~DMA_CCR_EN;

	// Stop timer
	TIM2->CR1 &= ~(1 << 0);

	// Make PA0 a GPIO output and hold it low forever to latch the green value
	GPIOA->BSRR = (1 << 16);

	GPIOA->MODER &= ~(3 << 0);
	GPIOA->MODER |= (1 << 0);
}

void set_GRB_color(uint32_t led, uint8_t green, uint8_t red, uint8_t blue)
{
	// Location of corresponding led in the array
	int offset = led * 24;

	// Green
	for(int bit_position = 0; bit_position < 8; bit_position++)
	{
		int bit_value = (green >> (7 - bit_position)) & 1;

		if(bit_value == 0)
		{
			pwm_values[offset + 0 + bit_position] = 6;
		}
		else
		{
			pwm_values[offset + 0 + bit_position] = 13;
		}
	}

	// Red
	for(int bit_position = 0; bit_position < 8; bit_position++)
	{
		int bit_value = (red >> (7 - bit_position)) & 1;

		if(bit_value == 0)
		{
			pwm_values[offset + 8 + bit_position] = 6;
		}
		else
		{
			pwm_values[offset + 8 + bit_position] = 13;
		}
	}

	// Blue
	for(int bit_position = 0; bit_position < 8; bit_position++)
	{
		int bit_value = (blue >> (7 - bit_position)) & 1;

		if(bit_value == 0)
		{
			pwm_values[offset + 16 + bit_position] = 6;
		}
		else
		{
			pwm_values[offset + 16 + bit_position] = 13;
		}
	}

	// Latch value at final location
	pwm_values[NUM_LEDS * 24] = 0;
}

void init_PWM_DMA()
{
	sysclk_init();
	pa0_init();
	timer_init();
	dma_init();
}

void clear_LEDS()
{
	for(int i = 0; i < NUM_LEDS; i++)
	{
		set_GRB_color(i, 0, 0, 0);
	}

	write_LED_strip();
}

void write_sequence1()
{
	int count = 0;

	init_PWM_DMA();

	// Orange: 50, 255, 0
	for(int i = 0; i < NUM_LEDS; i++)
	{
		if(count == 0)
		{
			set_GRB_color(i, 50, 150, 0);
		}

		if(count == 1)
		{
			set_GRB_color(i, 150, 0, 150);
		}

		if(count == 2)
		{
			set_GRB_color(i, 0, 128, 128);
		}

		count = (count + 1) % 3;
	}


	write_LED_strip();
}

void write_sequence2()
{
	int count = 0;

	init_PWM_DMA();

	// Orange: 50, 255, 0
	for(int i = 0; i < NUM_LEDS; i++)
	{
		if(count == 0)
		{
			set_GRB_color(i, 0, 150, 0);
		}

		if(count == 1)
		{
			set_GRB_color(i, 150, 0, 0);
		}

		if(count == 2)
		{
			set_GRB_color(i, 0, 0, 150);
		}

		count = (count + 1) % 3;
	}


	write_LED_strip();
}
