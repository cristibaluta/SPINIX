#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>

#include "hal_gpio.h"

// Logical pins are devicetree aliases in the target overlay. Pull resistor and active
// level are the flags of each `gpios` property, so gpio_pin_get_dt() already returns
// the active level. A missing alias leaves the entry empty (port == NULL).
#define PIN_SPEC(alias) GPIO_DT_SPEC_GET_OR(DT_ALIAS(alias), gpios, {0})

static const struct gpio_dt_spec pins[HAL_PIN_COUNT] = {
    [HAL_PIN_WHEEL] = PIN_SPEC(wheel_sensor),
    [HAL_PIN_CRANK] = PIN_SPEC(crank_sensor),
    [HAL_PIN_BUTTON] = PIN_SPEC(sw0),
    [HAL_PIN_PRESENCE] = PIN_SPEC(presence_sensor),
};

typedef struct {
    struct gpio_callback cb;
    hal_pin_t pin;
    hal_gpio_isr_t fn;
    void *ctx;
} irq_slot_t;

static irq_slot_t irq_slots[HAL_PIN_COUNT];

static const struct gpio_dt_spec *get_pin(hal_pin_t pin, int *err) {
    if ((unsigned)pin >= HAL_PIN_COUNT) {
        *err = HAL_ERR_INVALID;
        return NULL;
    }
    if (pins[pin].port == NULL || !gpio_is_ready_dt(&pins[pin])) {
        *err = HAL_ERR_NODEV;
        return NULL;
    }
    return &pins[pin];
}

int hal_gpio_input_init(hal_pin_t pin) {
    int err;
    const struct gpio_dt_spec *spec = get_pin(pin, &err);
    if (spec == NULL) return err;
    return gpio_pin_configure_dt(spec, GPIO_INPUT) == 0 ? HAL_OK : HAL_ERR_IO;
}

int hal_gpio_read(hal_pin_t pin) {
    int err;
    const struct gpio_dt_spec *spec = get_pin(pin, &err);
    if (spec == NULL) return err;
    int value = gpio_pin_get_dt(spec);
    return value < 0 ? HAL_ERR_IO : value;
}

static void on_edge(const struct device *port, struct gpio_callback *cb, gpio_port_pins_t mask) {
    ARG_UNUSED(port);
    ARG_UNUSED(mask);
    irq_slot_t *slot = CONTAINER_OF(cb, irq_slot_t, cb);
    slot->fn(slot->pin, slot->ctx);
}

int hal_gpio_irq_enable(hal_pin_t pin, hal_edge_t edge, hal_gpio_isr_t cb, void *ctx) {
    int err;
    const struct gpio_dt_spec *spec = get_pin(pin, &err);
    if (spec == NULL) return err;
    if (cb == NULL) return HAL_ERR_INVALID;

    gpio_flags_t flags;
    switch (edge) {
    case HAL_EDGE_TO_ACTIVE:   flags = GPIO_INT_EDGE_TO_ACTIVE; break;
    case HAL_EDGE_TO_INACTIVE: flags = GPIO_INT_EDGE_TO_INACTIVE; break;
    case HAL_EDGE_BOTH:        flags = GPIO_INT_EDGE_BOTH; break;
    default:                   return HAL_ERR_INVALID;
    }

    irq_slot_t *slot = &irq_slots[pin];
    slot->pin = pin;
    slot->fn = cb;
    slot->ctx = ctx;
    gpio_init_callback(&slot->cb, on_edge, BIT(spec->pin));
    if (gpio_add_callback_dt(spec, &slot->cb) != 0) return HAL_ERR_IO;
    return gpio_pin_interrupt_configure_dt(spec, flags) == 0 ? HAL_OK : HAL_ERR_IO;
}
