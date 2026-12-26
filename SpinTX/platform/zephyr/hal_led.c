#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>

#include "hal_led.h"
#include "hal_log.h"

APP_LOG_MODULE(hal_led);

// The board's devicetree provides the status LED as aliases: led0 = red, led1 = green,
// led2 = blue. Polarity (active low on the XIAO) comes from the devicetree flags.
#define LED_SPEC(alias) GPIO_DT_SPEC_GET_OR(DT_ALIAS(alias), gpios, {0})

static const struct gpio_dt_spec leds[3] = {
    LED_SPEC(led0),
    LED_SPEC(led1),
    LED_SPEC(led2),
};
static bool led_ok;

int hal_led_init(void)
{
    for (int i = 0; i < 3; i++) {
        if (leds[i].port == NULL || !gpio_is_ready_dt(&leds[i])) {
            APP_LOGW("status LED %d not available", i);
            return HAL_ERR_NODEV;
        }
        if (gpio_pin_configure_dt(&leds[i], GPIO_OUTPUT_INACTIVE) != 0) {
            return HAL_ERR_IO;
        }
    }
    led_ok = true;
    return HAL_OK;
}

int hal_led_set_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    if (!led_ok) {
        return HAL_ERR_NODEV;
    }
    const uint8_t value[3] = {r, g, b};
    for (int i = 0; i < 3; i++) {
        if (gpio_pin_set_dt(&leds[i], value[i] >= 128) != 0) {
            return HAL_ERR_IO;
        }
    }
    return HAL_OK;
}
