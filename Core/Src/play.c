#include "play.h"
#include "dfplayer.h"

static uint32_t rng_roll_1_to_3(void)
{
    int tries;

    for (tries = 0; tries < 10; tries++)
    {
        uint32_t timeout = 0;

        while (!(RNG->SR & RNG_SR_DRDY))
        {
            if (RNG->SR & (RNG_SR_SEIS | RNG_SR_CEIS))
            {
                RNG->SR &= ~(RNG_SR_SEIS | RNG_SR_CEIS);
                RNG->CR &= ~RNG_CR_RNGEN;
                RNG->CR |= RNG_CR_RNGEN;
                timeout = 0;
            }
            if (++timeout > 1000000U)
                return 0;
        }

        {
            uint32_t value = RNG->DR;

            if (value != UINT32_MAX)
                return (value % 3U) + 1U;
        }
    }

    return 0;
}

void play_random_track(uint8_t default_track)
{
    uint32_t track = rng_roll_1_to_3();
    char message[] = "Track: X\r\n";

    if (track == 0U)
        track = default_track;

    message[7] = (char)('0' + track);
    UART_SendString(USART2, message);
    UART_SendString(USART2, "Playing track...\r\n");
    DFPlayer_SendCommand(DFPLAYER_PLAY_TRACK, (uint16_t)track);
    UART_SendString(USART2, "Done!\r\n");
}
