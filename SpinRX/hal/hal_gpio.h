#pragma once

#include "hal_types.h"

// Logical pins. The physical pin, pull resistor and active level are board data
// (ESP: platform/esp_idf/board_pins.c). A pin the board doesn't have returns HAL_ERR_NODEV.
typedef enum {
    HAL_PIN_BUTTON,
    HAL_PIN_COUNT
} hal_pin_t;

int hal_gpio_input_init(hal_pin_t pin);
int hal_gpio_read(hal_pin_t pin);  // 1 = active, 0 = inactive, negative on error
