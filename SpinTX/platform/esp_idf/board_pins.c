#include "board_pins.h"

#include "pins.h"

const board_gpio_t board_gpios[HAL_PIN_COUNT] = {
    // Hall sensors pull the line low while the magnet passes.
    [HAL_PIN_WHEEL]    = {PIN_HALL_WHEEL, BOARD_PULL_UP, true},
    [HAL_PIN_CRANK]    = {PIN_HALL_CRANK, BOARD_PULL_UP, true},
    [HAL_PIN_BUTTON]   = {PIN_BUTTON,     BOARD_PULL_UP, true},
    // LD2410C OUT is high while someone is present. Not wired yet.
    [HAL_PIN_PRESENCE] = {-1,             BOARD_PULL_NONE, false},
};

const board_uart_t board_uarts[HAL_UART_COUNT] = {
    // Receive-only: GPIO 21 (PIN_GPS_TX) is also the UART0 console TX, so leave TX unrouted.
    [HAL_UART_GPS] = {.port = 1, .tx_gpio = -1, .rx_gpio = PIN_GPS_RX},
};
