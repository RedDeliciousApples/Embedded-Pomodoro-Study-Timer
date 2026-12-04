/*
 * dfplayer.h
 *
 *  Created on: Nov 12, 2026
 *      Author: christian
 */

#ifndef INC_DFPLAYER_H_
#define INC_DFPLAYER_H_

#include <stdint.h>
#include "stm32l476xx.h"

typedef enum
{
    // Playback control
    DFPLAYER_NEXT           = 0x01,
    DFPLAYER_PREVIOUS       = 0x02,
    DFPLAYER_PLAY_TRACK     = 0x03,
    DFPLAYER_VOLUME_UP      = 0x04,
    DFPLAYER_VOLUME_DOWN    = 0x05,
    DFPLAYER_SET_VOLUME     = 0x06,
    DFPLAYER_SET_EQ         = 0x07,
    DFPLAYER_SET_MODE       = 0x08,
    DFPLAYER_SET_SOURCE     = 0x09,
    DFPLAYER_SLEEP          = 0x0A,
    DFPLAYER_WAKE           = 0x0B,
    DFPLAYER_RESET          = 0x0C,
    DFPLAYER_PLAY           = 0x0D,
    DFPLAYER_PAUSE          = 0x0E,
    DFPLAYER_PLAY_FOLDER    = 0x0F,
    DFPLAYER_VOLUME_ADJUST  = 0x10,
    DFPLAYER_REPEAT_TRACK   = 0x11,
    DFPLAYER_PLAY_MP3_FOLDER = 0x12,
    DFPLAYER_PLAY_FOLDER_FILE = 0x14,
    DFPLAYER_STOP           = 0x16,
    DFPLAYER_RANDOM         = 0x18,

    // Queries
    DFPLAYER_QUERY_STATUS       = 0x42,
    DFPLAYER_QUERY_VOLUME       = 0x43,
    DFPLAYER_QUERY_EQ           = 0x44,
    DFPLAYER_QUERY_MODE         = 0x45,
    DFPLAYER_QUERY_VERSION      = 0x46,
    DFPLAYER_QUERY_TF_COUNT     = 0x47,
    DFPLAYER_QUERY_UDISK_COUNT  = 0x48,
    DFPLAYER_QUERY_FLASH_COUNT  = 0x49,
    DFPLAYER_QUERY_TF_TRACK     = 0x4B,
    DFPLAYER_QUERY_UDISK_TRACK  = 0x4C,
    DFPLAYER_QUERY_FLASH_TRACK  = 0x4D,

    // Protocol responses / notifications
    DFPLAYER_INIT_DONE          = 0x3F,
    DFPLAYER_ACK                = 0x41,
    DFPLAYER_ERROR              = 0x40,
    DFPLAYER_TF_FINISHED        = 0x3D,
    DFPLAYER_TF_INSERTED        = 0x3A,
    DFPLAYER_TF_REMOVED         = 0x3B

} DFPlayer_Command;

/* Source values for DFPLAYER_SET_SOURCE */
#define DFPLAYER_SOURCE_USB     1U
#define DFPLAYER_SOURCE_TF      2U
#define DFPLAYER_SOURCE_AUX     3U
#define DFPLAYER_SOURCE_SLEEP   4U
#define DFPLAYER_SOURCE_FLASH   5U

void Clock_Init(void);
void UART_Init(void);
void UART_SendChar(USART_TypeDef *uart, char c);
void UART_SendHex(USART_TypeDef *uart, uint8_t value);
void UART_SendNumber(USART_TypeDef *uart, uint32_t value);
void UART_SendString(USART_TypeDef *uart, const char *str);

int DFPlayer_Init(uint32_t timeout_ms, uint8_t volume);
int DFPlayer_WaitInit(uint32_t timeout_ms);
int DFPlayer_SendCommand(DFPlayer_Command cmd, uint16_t param);
int DFPlayer_ReadResponse(void);
int DFPlayer_PlayTrack(uint16_t track);
void DFPlayer_FlushRx(void);

#endif /* INC_DFPLAYER_H_ */
