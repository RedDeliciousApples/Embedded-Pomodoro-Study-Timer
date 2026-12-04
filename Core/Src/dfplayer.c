/*
 * dfplayer.c
 *
 *  Created on: Nov 12, 2026
 *      Author: christian
 */


#include "dfplayer.h"
#include "stm32l4xx_hal.h"

void Clock_Init(void)
{
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY));

    // Select HSI16 as SYSCLK
    RCC->CFGR &= ~RCC_CFGR_SW;
    RCC->CFGR |= RCC_CFGR_SW_0;

    while ((RCC->CFGR & RCC_CFGR_SWS)
           != RCC_CFGR_SWS_HSI);

    // AHB, APB1, APB2 prescalers = 1
    RCC->CFGR &= ~(RCC_CFGR_HPRE |
                   RCC_CFGR_PPRE1 |
                   RCC_CFGR_PPRE2);
}

void UART_Init(void)
{
    // Enable GPIOA and GPIOB
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN |
                    RCC_AHB2ENR_GPIOBEN;

    // Enable USART1 and USART2 clocks
    RCC->APB2ENR  |= RCC_APB2ENR_USART1EN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;

    // USART1: PB6 (TX), PB7 (RX), AF7
    GPIOB->MODER &= ~((3U << 12) | (3U << 14));
    GPIOB->MODER |=  ((2U << 12) | (2U << 14));

    GPIOB->AFR[0] &= ~((0xFU << 24) | (0xFU << 28));
    GPIOB->AFR[0] |=  ((7U << 24) | (7U << 28));

    // USART2: PA2 (TX), PA3 (RX), AF7
    GPIOA->MODER &= ~((3U << 4) | (3U << 6));
    GPIOA->MODER |=  ((2U << 4) | (2U << 6));

    GPIOA->AFR[0] &= ~((0xFU << 8) | (0xFU << 12));
    GPIOA->AFR[0] |=  ((7U << 8) | (7U << 12));

    // Select PCLK as the clock for each USART
    RCC->CCIPR &= ~(RCC_CCIPR_USART1SEL |
                    RCC_CCIPR_USART2SEL);

    // Disable USARTs during configuration
    USART1->CR1 = 0;
    USART2->CR1 = 0;

    // 8 data bits, 1 stop bit, no flow control
    USART1->CR2 = 0;
    USART1->CR3 = 0;
    USART2->CR2 = 0;
    USART2->CR3 = 0;

    // Set baud rates (16 MHz peripheral clocks)
    USART1->BRR = 1667;  // 9600 baud
    USART2->BRR = 139;   // 115200 baud

    // Enable transmitter, receiver, and USART
    USART1->CR1 = USART_CR1_TE |
                  USART_CR1_RE |
                  USART_CR1_UE;

    USART2->CR1 = USART_CR1_TE |
                  USART_CR1_RE |
                  USART_CR1_UE;
}
void UART_SendChar(USART_TypeDef *uart, char c){
	uint32_t start = HAL_GetTick();
	while (!(uart->ISR & USART_ISR_TXE))
		if ((HAL_GetTick() - start) >= 100)
			return;
	uart->TDR = (uint8_t)c;
}

void UART_SendHex(USART_TypeDef *uart, uint8_t value)
{
    const char hex[] = "0123456789ABCDEF";

    UART_SendChar(uart, hex[value >> 4]);
    UART_SendChar(uart, hex[value & 0x0F]);
}

// Returns 1 and stores the byte if one arrives within timeout_ms, else 0
static int UART_ReadCharTimeout(USART_TypeDef *uart, uint8_t *out, uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();

    for (;;)
    {
        uint32_t isr = uart->ISR;

        if (isr & (USART_ISR_FE | USART_ISR_NE))
        {
            uart->ICR = USART_ICR_FECF | USART_ICR_NCF | USART_ICR_ORECF;
            (void)uart->RDR;
            continue;
        }

        if (isr & USART_ISR_ORE)
            uart->ICR = USART_ICR_ORECF;

        if (isr & USART_ISR_RXNE)
            break;

        if ((HAL_GetTick() - start) >= timeout_ms)
            return 0;
    }

    *out = (uint8_t)uart->RDR;
    return 1;
}

static int DFPlayer_ReadFrame(uint8_t *frame, uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    int n = 0;
    uint8_t b;

    for (;;)
    {
        uint32_t elapsed = HAL_GetTick() - start;

        if (elapsed >= timeout_ms ||
            !UART_ReadCharTimeout(USART1, &b, timeout_ms - elapsed))
            return 0;

        if (n == 0 && b != 0x7E)
            continue;

        frame[n++] = b;

        if (n == 10)
        {
            uint16_t sum = 0;

            for (int i = 1; i <= 6; i++)
                sum += frame[i];

            sum += (uint16_t)((frame[7] << 8) | frame[8]);

            if (frame[9] == 0xEF && sum == 0)
                return 1;

            n = 0;
        }
    }
}

int DFPlayer_ReadResponse(void)
{
    uint8_t frame[10];
    uint32_t start = HAL_GetTick();

    while ((HAL_GetTick() - start) < 500)
    {
        if (!DFPlayer_ReadFrame(frame, 500 - (HAL_GetTick() - start)))
            break;

        if (frame[3] == DFPLAYER_ACK)
        {
            UART_SendString(USART2, "DFPlayer: OK\r\n");
            return 1;
        }

        if (frame[3] == DFPLAYER_ERROR)
        {
            UART_SendString(USART2, "DFPlayer error: ");
            UART_SendHex(USART2, frame[6]);
            UART_SendString(USART2, "\r\n");
            return 0;
        }
    }

    UART_SendString(USART2, "DFPlayer: no response (check wiring)\r\n");
    return 0;
}

int DFPlayer_WaitInit(uint32_t timeout_ms)
{
    uint8_t frame[10];
    uint32_t start = HAL_GetTick();

    while ((HAL_GetTick() - start) < timeout_ms)
    {
        if (!DFPlayer_ReadFrame(frame, timeout_ms - (HAL_GetTick() - start)))
            break;

        if (frame[3] == DFPLAYER_INIT_DONE)
            return 1;
    }

    return 0;
}

int DFPlayer_Init(uint32_t timeout_ms, uint8_t volume)
{
    int ready;

    UART_SendString(USART2, "Waiting for DFPlayer...\r\n");
    ready = DFPlayer_WaitInit(timeout_ms);
    if (!ready)
        UART_SendString(USART2, "Init message not seen, continuing\r\n");

    UART_SendString(USART2, "Selecting SD card...\r\n");
    DFPlayer_SendCommand(DFPLAYER_SET_SOURCE, 2);

    UART_SendString(USART2, "Setting volume...\r\n");
    DFPlayer_SendCommand(DFPLAYER_SET_VOLUME, volume);

    return ready;
}

void UART_SendString(USART_TypeDef *uart, const char *str)
{
    while (*str)
    {
        UART_SendChar(uart, *str++);
    }
}

int DFPlayer_SendCommand(DFPlayer_Command cmd, uint16_t param)
{
    static uint32_t last_done = 0;

    uint8_t packet[10] = {
        0x7E, 0xFF, 0x06,
        cmd,
        0x01,   // feedback: module ACKs each command
        (uint8_t)(param >> 8),
        (uint8_t)param,
        0, 0,
        0xEF
    };

    uint16_t sum = 0;

    for (int i = 1; i <= 6; i++)
        sum += packet[i];

    uint16_t checksum = (uint16_t)(0U - sum);

    packet[7] = (uint8_t)(checksum >> 8);
    packet[8] = (uint8_t)checksum;

    for (int attempt = 0; attempt < 3; attempt++)
    {
        while ((HAL_GetTick() - last_done) < 100);

        for (int i = 0; i < 10; i++)
            UART_SendChar(USART1, packet[i]);

        int ok = DFPlayer_ReadResponse();
        last_done = HAL_GetTick();

        if (ok)
            return 1;
    }

    return 0;
}
