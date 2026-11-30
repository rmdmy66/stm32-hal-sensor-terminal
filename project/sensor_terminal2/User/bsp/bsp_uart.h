/*
 * bsp_uart.h
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */

#ifndef INC_BSP_UART_H_
#define INC_BSP_UART_H_

#include <stdint.h>

void bsp_uart_init(void);
void bsp_uart_poll(void);
void bsp_uart_echo_poll(void);
void bsp_uart_flush(void);

uint32_t bsp_uart_write(const uint8_t *data, uint32_t len);
uint32_t bsp_uart_read(uint8_t *dst, uint32_t len);
uint32_t bsp_uart_available(void);
uint32_t bsp_uart_rx_overflow_count(void);
uint32_t bsp_uart_tx_overflow_count(void);
uint32_t bsp_uart_error_count(void);

#endif /* INC_BSP_UART_H_ */
