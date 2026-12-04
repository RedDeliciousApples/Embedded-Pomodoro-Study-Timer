
#include "stm32l476xx.h"
#include "stm32l4xx_hal.h"
#include <stdint.h>
#include "dfplayer.h"
#include "play.h"
#include "ws2812b.h"
#include "rtc.h"

#define TIMER_SECONDS 10U

static int init_rng(void)
{
    uint32_t timeout;

    RCC->CR |= RCC_CR_HSION;
    for (timeout = 0; !(RCC->CR & RCC_CR_HSIRDY); timeout++)
    {
        if (timeout > 2000000U)
            return 0;
    }

    RCC->PLLCFGR = (RCC->PLLCFGR & ~(RCC_PLLCFGR_PLLSRC | RCC_PLLCFGR_PLLM))
                 | RCC_PLLCFGR_PLLSRC_HSI;
    RCC->PLLSAI1CFGR = (RCC->PLLSAI1CFGR &
                         ~(RCC_PLLSAI1CFGR_PLLSAI1N | RCC_PLLSAI1CFGR_PLLSAI1Q))
                      | (18U << RCC_PLLSAI1CFGR_PLLSAI1N_Pos)
                      | RCC_PLLSAI1CFGR_PLLSAI1Q_1
                      | RCC_PLLSAI1CFGR_PLLSAI1QEN;

    RCC->CR |= RCC_CR_PLLSAI1ON;
    for (timeout = 0; !(RCC->CR & RCC_CR_PLLSAI1RDY); timeout++)
    {
        if (timeout > 2000000U)
            return 0;
    }

    RCC->CCIPR = (RCC->CCIPR & ~RCC_CCIPR_CLK48SEL) | RCC_CCIPR_CLK48SEL_0;
    RCC->AHB2ENR |= RCC_AHB2ENR_RNGEN;
    RNG->CR |= RNG_CR_RNGEN;

    return 1;
}

int main(void)
{
    struct config {
        int volume;
        uint8_t track;
    } my_config = {15, 1};

    HAL_Init();
    UART_Init();
    init_PWM_DMA();
    clear_LEDS();

    SystemCoreClockUpdate();
    HAL_InitTick(TICK_INT_PRIORITY);

    if (!init_rtc(TIMER_SECONDS))
    {
        UART_SendString(USART2, "RTC initialization failed\r\n");
        while (1) {}
    }

    if (!init_rng())
    {
        UART_SendString(USART2, "RNG initialization failed\r\n");
    }

    UART_SendString(USART2, "STM32 initialized!\r\n");
    DFPlayer_Init(3000, (uint8_t)my_config.volume);

    while (1)
    {
        if(write_val == 1)
        {
            if(rtc_event_count % 2 == 0) {
                write_sequence2();
            }
            else
            {
                write_sequence1();
            }
            play_random_track(my_config.track);
            write_val = 0;
        }
    }
}

