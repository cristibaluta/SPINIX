#include "hal_gpio.h"

#include "board_pins.h"
#include "driver/gpio.h"

typedef struct {
    hal_gpio_isr_t cb;
    void *ctx;
    hal_pin_t pin;
} irq_slot_t;

static irq_slot_t s_irq[HAL_PIN_COUNT];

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

static void HAL_ISR_ATTR gpio_isr(void *arg) {
    const irq_slot_t *slot = arg;
    slot->cb(slot->pin, slot->ctx);
}

static gpio_int_type_t to_intr_type(hal_edge_t edge, bool active_low) {
    switch (edge) {
    case HAL_EDGE_TO_ACTIVE:   return active_low ? GPIO_INTR_NEGEDGE : GPIO_INTR_POSEDGE;
    case HAL_EDGE_TO_INACTIVE: return active_low ? GPIO_INTR_POSEDGE : GPIO_INTR_NEGEDGE;
    default:                   return GPIO_INTR_ANYEDGE;
    }
}

// Needs the GPIO ISR service, installed once in platform_init().
int hal_gpio_irq_enable(hal_pin_t pin, hal_edge_t edge, hal_gpio_isr_t cb, void *ctx) {
    const board_gpio_t *b = lookup(pin);
    if (b == NULL) return HAL_ERR_NODEV;
    if (cb == NULL) return HAL_ERR_INVALID;

    s_irq[pin] = (irq_slot_t){.cb = cb, .ctx = ctx, .pin = pin};
    esp_err_t err = gpio_set_intr_type(b->gpio, to_intr_type(edge, b->active_low));
    if (err == ESP_OK) err = gpio_isr_handler_add(b->gpio, gpio_isr, &s_irq[pin]);
    if (err == ESP_OK) err = gpio_intr_enable(b->gpio);
    return err == ESP_OK ? HAL_OK : HAL_ERR_IO;
}
