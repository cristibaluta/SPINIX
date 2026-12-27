#include "board_pins.h"

#include "pins.h"

const board_gpio_t board_gpios[HAL_PIN_COUNT] = {
    [HAL_PIN_BUTTON] = {PIN_BUTTON, BOARD_PULL_UP, true},
};
