#include "hal_gpio.h"

#include "board_pins.h"
#include "driver/gpio.h"

static const board_gpio_t *lookup(hal_pin_t pin) {
    if ((unsigned)pin >= HAL_PIN_COUNT || board_gpios[pin].gpio < 0) return NULL;
    return &board_gpios[pin];
}

int hal_gpio_input_init(hal_pin_t pin) {
    const board_gpio_t *b = lookup(pin);
    if (b == NULL) return HAL_ERR_NODEV;

    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << b->gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = b->pull == BOARD_PULL_UP ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = b->pull == BOARD_PULL_DOWN ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    return gpio_config(&cfg) == ESP_OK ? HAL_OK : HAL_ERR_IO;
}

int hal_gpio_read(hal_pin_t pin) {
    const board_gpio_t *b = lookup(pin);
    if (b == NULL) return HAL_ERR_NODEV;
    return gpio_get_level(b->gpio) ^ (b->active_low ? 1 : 0);
}
