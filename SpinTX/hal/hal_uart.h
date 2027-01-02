#pragma once

#include "hal_types.h"

// Logical UARTs. Port and pins are board data.
typedef enum {
    HAL_UART_GPS,
    HAL_UART_COUNT
} hal_uart_t;

// Starts receiving into a driver buffer in the background.
int hal_uart_open(hal_uart_t uart, uint32_t baud);
// Waits until at least one byte arrives or the timeout expires.
// Returns bytes read (0 on timeout) or a negative error.
int hal_uart_read(hal_uart_t uart, uint8_t *buf, size_t len, uint32_t timeout_ms);
// Changes the baud rate of an open UART and drops the bytes received so far.
int hal_uart_set_baud(hal_uart_t uart, uint32_t baud);
// Sends len bytes, waiting until the driver has taken them.
// HAL_ERR_NODEV if the board has no TX pin for this UART.
int hal_uart_write(hal_uart_t uart, const uint8_t *data, size_t len);
