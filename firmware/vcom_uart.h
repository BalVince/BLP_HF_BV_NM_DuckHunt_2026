/*
 * vcom_uart.h
 *
 *  Created on: 2026. dec. 14.
 *      Author: Vince
 */

#ifndef VCOM_UART_H_
#define VCOM_UART_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize STK3700 onboard VCOM (UART0 Loc1: PE0 TX, PE1 RX, PF7 enable).
 *
 * @param[in] baudrate Target UART baud rate (e.g., 115200).
 */
void VcomUart_Init(uint32_t baudrate);

/**
 * @brief Non-blocking read of one byte from the RX interrupt ring buffer.
 *
 * @param[out] outByte Destination for the received byte.
 * @return true if a byte was available and stored in outByte; false if empty.
 */
bool VcomUart_ReadByte(uint8_t *outByte);

/**
 * @brief Transmit a raw byte buffer over VCOM UART0.
 *
 * @param[in] data Pointer to bytes to send.
 * @param[in] len  Number of bytes to send.
 */
void VcomUart_Write(const void *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* VCOM_UART_H_ */
