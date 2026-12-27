#pragma once

// Board data for the ESP HAL implementations (not part of the HAL API).

#include <stdbool.h>

#include "hal_gpio.h"
#include "hal_uart.h"

typedef enum {
    BOARD_PULL_NONE,
    BOARD_PULL_UP,
    BOARD_PULL_DOWN,
} board_pull_t;

typedef struct {
    int gpio;  // -1 = not connected on this board
    board_pull_t pull;
    bool active_low;
} board_gpio_t;

typedef struct {
    int port;
    int tx_gpio;  // -1 = not routed
    int rx_gpio;
} board_uart_t;

extern const board_gpio_t board_gpios[HAL_PIN_COUNT];
extern const board_uart_t board_uarts[HAL_UART_COUNT];
