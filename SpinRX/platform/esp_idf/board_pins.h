#pragma once

// Board data for the ESP HAL implementations (not part of the HAL API).

#include <stdbool.h>

#include "hal_gpio.h"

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

extern const board_gpio_t board_gpios[HAL_PIN_COUNT];
