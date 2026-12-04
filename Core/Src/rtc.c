#include "rtc.h"
#include "ws2812b.h"

volatile uint32_t rtc_event_count = 0;
volatile uint32_t write_val = 0;
int init_rtc(uint32_t seconds)
{
	if (seconds == 0U || seconds > 65536U)
		return 0;

	// Turn on PWR peripheral clock
	RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;

	// Requests permission to modify the backup domain
	PWR->CR1 |= PWR_CR1_DBP;

	// Verify that DBP is set before modifying protected backup-domain registers
	while(!(PWR->CR1 & PWR_CR1_DBP))
	{

	}

	RCC->BDCR |= RCC_BDCR_BDRST;
	RCC->BDCR &= ~RCC_BDCR_BDRST;

	// Use LSI oscillator running at ~32 kHz
	// Enable LSI and wait for it to become ready
	RCC->CSR |= RCC_CSR_LSION;

	while(!(RCC->CSR & RCC_CSR_LSIRDY))
	{

	}

	// Select LSI as the RTC clock source
	RCC->BDCR &= ~RCC_BDCR_RTCSEL;
	RCC->BDCR |= (2 << RCC_BDCR_RTCSEL_Pos);

	// Enable RTC clock
	RCC->BDCR |= RCC_BDCR_RTCEN;

	// Unlock write protection (pg. 1220 on manual)
	RTC->WPR = 0xCA;
	RTC->WPR = 0x53;

	// Enter RTC initialization mode; wait until initialization allowed
	RTC->ISR |= RTC_ISR_INIT;

	while(!(RTC->ISR & RTC_ISR_INITF))
	{

	}

	// Configure RTC prescalers
	// LSI is 32 kHz, we want to divide it down to 1 Hz for easier configuration
	// 1 Hz = 1 tick per second
	RTC->PRER &= ~RTC_PRER_PREDIV_A;
	RTC->PRER |= (127 << RTC_PRER_PREDIV_A_Pos);

	RTC->PRER &= ~RTC_PRER_PREDIV_S;
	RTC->PRER |= (249 << RTC_PRER_PREDIV_S_Pos);

	// Exit initialization mode
	RTC->ISR &= ~RTC_ISR_INIT;

	// Clear WUTE in RTC->CR to disable wakeup timer
	RTC->CR &= ~RTC_CR_WUTE;

	// Wait until WUTWF in RTC->ISR becomes 1, meaning we have permission to configure
	while(!(RTC->ISR & RTC_ISR_WUTWF))
	{

	}

	// Select ck_spre (1 Hz) as wakeup clock
	RTC->CR &= ~RTC_CR_WUCKSEL;
	RTC->CR |= (4 << RTC_CR_WUCKSEL_Pos);

	// Set wakeup interval
	RTC->WUTR = seconds - 1U;

	// Clear old WUTF flag
	RTC->ISR &= ~RTC_ISR_WUTF;

	// EXTI line 20's pending flag (for previous interrupts)
	EXTI->PR1 = EXTI_PR1_PIF20;

	// Enable WUTIE
	RTC->CR |= RTC_CR_WUTIE;

	// EXTI: enable rising-edge interrupt route on line 20
	EXTI->RTSR1 |= EXTI_RTSR1_RT20;

	// EXTI: enable EXTI line to pass the interrupt/wakeup request
	EXTI->IMR1 |= EXTI_IMR1_IM20;

	// NVIC: enable RTC_WKUP_IRQn
	NVIC_EnableIRQ(RTC_WKUP_IRQn);

	// Enable WUTE
	RTC->CR |= RTC_CR_WUTE;

	// Restore write protection
	RTC->WPR = 0xFF;

	return 1;
}

void RTC_WKUP_IRQHandler()
{
	// Check source
	    if((RTC->ISR & RTC_ISR_WUTF) && (RTC->CR & RTC_CR_WUTIE))
	    {
	        rtc_event_count++;
	        write_val = 1;
	    }

	    // Clear both RTC's WUTF flag and EXTI line 20's pending flag
	    RTC->ISR &= ~RTC_ISR_WUTF;
	    EXTI->PR1 = EXTI_PR1_PIF20;
}
