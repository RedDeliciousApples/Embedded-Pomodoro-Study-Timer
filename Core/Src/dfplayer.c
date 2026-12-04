/*
 * dfplayer.c
 *
 *  Created on: Nov 12, 2026
 *      Author: christian
 */


#include "dfplayer.h"
#include "stm32l4xx_hal.h"

/* How long to wait for the module to answer one command. */
#define DFP_REPLY_TIMEOUT_MS    500U
/* After the ACK arrives, keep listening this long for the NACK that follows
 * when the module accepted the command but could not carry it out. */
#define DFP_POST_ACK_MS         300U
/* Queries are much slower than commands on some clones. */
#define DFP_QUERY_TIMEOUT_MS    1500U
#define DFP_MAX_ATTEMPTS        3U
#define DFP_COMMAND_GAP_MS      100U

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

    // Make sure the pins are pushed/pulled and not left floating
    GPIOB->PUPDR &= ~((3U << 12) | (3U << 14));
    GPIOB->PUPDR |=  ((1U << 12) | (1U << 14));   // pull-up on TX and RX

    GPIOB->OTYPER &= ~((1U << 6) | (1U << 7));    // push-pull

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

void UART_SendNumber(USART_TypeDef *uart, uint32_t value)
{
    char digits[10];
    int count = 0;

    if (value == 0U)
    {
        UART_SendChar(uart, '0');
        return;
    }

    while (value > 0U && count < (int)sizeof(digits))
    {
        digits[count++] = (char)('0' + (value % 10U));
        value /= 10U;
    }

    while (count > 0)
        UART_SendChar(uart, digits[--count]);
}

void UART_SendString(USART_TypeDef *uart, const char *str)
{
    uint32_t start;

    while (*str)
    {
        UART_SendChar(uart, *str++);
    }

    // Wait for the last byte to actually leave the shift register. Without
    // this, anything that reconfigures the clock right afterwards (for
    // example init_PWM_DMA()) corrupts the tail of the message.
    start = HAL_GetTick();
    while (!(uart->ISR & USART_ISR_TC))
    {
        if ((HAL_GetTick() - start) >= 100)
            break;
    }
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

void DFPlayer_FlushRx(void)
{
    uint32_t start = HAL_GetTick();

    for (;;)
    {
        uint32_t isr = USART1->ISR;

        if (isr & (USART_ISR_FE | USART_ISR_NE | USART_ISR_ORE))
            USART1->ICR = USART_ICR_FECF | USART_ICR_NCF | USART_ICR_ORECF;

        if (isr & USART_ISR_RXNE)
        {
            (void)USART1->RDR;
            start = HAL_GetTick();      // keep draining while data keeps coming
        }
        else if ((HAL_GetTick() - start) >= 5U)
        {
            break;
        }
    }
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

static const char *DFPlayer_ErrorText(uint8_t code)
{
    switch (code)
    {
    case 0x01: return "error 01: module busy or not initialized";
    case 0x02: return "error 02: module is in sleep mode";
    case 0x03: return "error 03: serial receive error";
    case 0x04: return "error 04: bad checksum (wiring/noise)";
    case 0x05: return "error 05: track number out of range";
    case 0x06: return "error 06: track/file not found";
    case 0x07: return "error 07: insertion error";
    case 0x08: return "error 08: SD card read failed";
    default:   return "error: unknown";
    }
}

int DFPlayer_ReadResponse(void)
{
    uint8_t frame[10];
    uint32_t start = HAL_GetTick();
    int got_ack = 0;

    while (!got_ack || (HAL_GetTick() - start) < DFP_POST_ACK_MS)
    {
        uint32_t elapsed = HAL_GetTick() - start;
        uint32_t window  = got_ack ? DFP_POST_ACK_MS : DFP_REPLY_TIMEOUT_MS;

        if (elapsed >= window)
            break;

        if (!DFPlayer_ReadFrame(frame, window - elapsed))
            break;

        if (frame[3] == DFPLAYER_ERROR)
        {
            UART_SendString(USART2, "DFPlayer ");
            UART_SendString(USART2, DFPlayer_ErrorText(frame[6]));
            UART_SendString(USART2, "\r\n");
            return 0;
        }

        if (frame[3] == DFPLAYER_ACK && !got_ack)
        {
            got_ack = 1;
            UART_SendString(USART2, "DFPlayer: OK\r\n");
        }
    }

    if (got_ack)
        return 1;

    UART_SendString(USART2, "DFPlayer: no response (check wiring)\r\n");
    return 0;
}

int DFPlayer_WaitInit(uint32_t timeout_ms)
{
    uint8_t frame[10];
    uint32_t start = HAL_GetTick();

    while ((HAL_GetTick() - start) < timeout_ms)
    {
        uint32_t elapsed = HAL_GetTick() - start;

        if (!DFPlayer_ReadFrame(frame, timeout_ms - elapsed))
            break;

        if (frame[3] == DFPLAYER_INIT_DONE)
        {
            UART_SendString(USART2, "DFPlayer init done, source: ");
            UART_SendNumber(USART2, frame[6]);
            UART_SendString(USART2, "\r\n");
            return 1;
        }
    }

    return 0;
}

// Sends a frame without waiting for (or expecting) a reply.
static void DFPlayer_SendRaw(DFPlayer_Command cmd, uint16_t param)
{
    uint8_t packet[10] = {
        0x7E, 0xFF, 0x06,
        (uint8_t)cmd,
        0x00,   // feedback: none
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

    for (int i = 0; i < 10; i++)
        UART_SendChar(USART1, packet[i]);
}

// Sends a query command and returns the parameter byte of the matching answer.
static int DFPlayer_Query(DFPlayer_Command cmd, uint8_t *answer)
{
    uint8_t packet[10] = {
        0x7E, 0xFF, 0x06,
        (uint8_t)cmd,
        0x01,
        0, 0,
        0, 0,
        0xEF
    };
    uint8_t frame[10];
    uint16_t sum = 0;
    uint32_t start;

    for (int i = 1; i <= 6; i++)
        sum += packet[i];

    uint16_t checksum = (uint16_t)(0U - sum);

    packet[7] = (uint8_t)(checksum >> 8);
    packet[8] = (uint8_t)checksum;

    DFPlayer_FlushRx();

    for (int i = 0; i < 10; i++)
        UART_SendChar(USART1, packet[i]);

    start = HAL_GetTick();

    while ((HAL_GetTick() - start) < DFP_QUERY_TIMEOUT_MS)
    {
        uint32_t elapsed = HAL_GetTick() - start;

        if (!DFPlayer_ReadFrame(frame, DFP_QUERY_TIMEOUT_MS - elapsed))
            break;

        if (frame[3] == (uint8_t)cmd)
        {
            *answer = frame[6];
            return 1;
        }

        if (frame[3] == DFPLAYER_ERROR)
            return 0;
    }

    return 0;
}

int DFPlayer_Init(uint32_t timeout_ms, uint8_t volume)
{
    int ready;
    uint8_t count;

    UART_SendString(USART2, "Waiting for DFPlayer...\r\n");
    ready = DFPlayer_WaitInit(timeout_ms);

    if (!ready)
    {
        /* The module only sends 0x3F once after power-on. If the MCU was
         * reset (but the module was not) we never see it, and the module may
         * still consider itself busy. A reset puts both ends back in sync. */
        UART_SendString(USART2, "Init message not seen, resetting module...\r\n");
        DFPlayer_FlushRx();
        DFPlayer_SendRaw(DFPLAYER_RESET, 0);
        HAL_Delay(1000);
        ready = DFPlayer_WaitInit(timeout_ms);

        if (!ready)
            UART_SendString(USART2, "Still no init message, continuing\r\n");
    }

    UART_SendString(USART2, "Selecting SD card...\r\n");
    DFPlayer_SendCommand(DFPLAYER_SET_SOURCE, DFPLAYER_SOURCE_TF);
    HAL_Delay(200);

    UART_SendString(USART2, "Setting volume...\r\n");
    DFPlayer_SendCommand(DFPLAYER_SET_VOLUME, volume);

    /* Diagnostic: how many files does the module actually see on the card? */
    if (DFPlayer_Query(DFPLAYER_QUERY_TF_COUNT, &count))
    {
        UART_SendString(USART2, "TF card file count: ");
        UART_SendNumber(USART2, count);
        UART_SendString(USART2, "\r\n");
    }

    return ready;
}

int DFPlayer_SendCommand(DFPlayer_Command cmd, uint16_t param)
{
    static uint32_t last_done = 0;

    uint8_t packet[10] = {
        0x7E, 0xFF, 0x06,
        (uint8_t)cmd,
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

    for (uint32_t attempt = 0; attempt < DFP_MAX_ATTEMPTS; attempt++)
    {
        while ((HAL_GetTick() - last_done) < DFP_COMMAND_GAP_MS);

        /* Throw away anything left over from a previous command so a stale
         * ACK/NACK is never mistaken for the answer to this one. */
        DFPlayer_FlushRx();

        for (int i = 0; i < 10; i++)
            UART_SendChar(USART1, packet[i]);

        int ok = DFPlayer_ReadResponse();
        last_done = HAL_GetTick();

        if (ok)
            return 1;

        if (attempt + 1U < DFP_MAX_ATTEMPTS)
        {
            /* Most common cause of a NACK is that the previous track is still
             * playing. Stop, let the decoder settle, then try again. */
            DFPlayer_SendRaw(DFPLAYER_STOP, 0);
            HAL_Delay(300);
            DFPlayer_FlushRx();
            last_done = HAL_GetTick();
        }
    }

    return 0;
}

int DFPlayer_PlayTrack(uint16_t track)
{
    if (!DFPlayer_SendCommand(DFPLAYER_PLAY_TRACK, track))
    {
        UART_SendString(USART2, "Track not started. Command 0x03 needs a 4-digit file in the SD root, e.g. 0004.mp3\r\n");
        return 0;
    }

    return 1;
}
