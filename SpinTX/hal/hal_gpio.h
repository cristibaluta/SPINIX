#pragma once

#include "hal_types.h"
#include "hal_os.h"  // HAL_ISR_ATTR

// Logical pins. The physical pin, pull resistor and active level are board data:
// ESP in platform/esp_idf/board_pins.c, Zephyr in devicetree aliases of the target overlay.
// A pin the board doesn't have returns HAL_ERR_NODEV.
typedef enum {
    HAL_PIN_WHEEL,     // hall sensor, wheel magnet
    HAL_PIN_CRANK,     // hall sensor, crank magnet
    HAL_PIN_BUTTON,
    HAL_PIN_PRESENCE,  // LD2410C OUT
    HAL_PIN_COUNT
} hal_pin_t;

typedef enum {
    HAL_EDGE_TO_ACTIVE,
    HAL_EDGE_TO_INACTIVE,
    HAL_EDGE_BOTH,
} hal_edge_t;

// Runs in interrupt context: mark it HAL_ISR_ATTR and only call ISR-safe HAL functions
// (hal_now_us, hal_critical_*, hal_queue_send_from_isr).
typedef void (*hal_gpio_isr_t)(hal_pin_t pin, void *ctx);

int hal_gpio_input_init(hal_pin_t pin);
int hal_gpio_read(hal_pin_t pin);  // 1 = active, 0 = inactive, negative on error
int hal_gpio_irq_enable(hal_pin_t pin, hal_edge_t edge, hal_gpio_isr_t cb, void *ctx);
