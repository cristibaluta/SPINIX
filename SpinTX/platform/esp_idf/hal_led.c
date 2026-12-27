#include "hal_led.h"

#include "hal_log.h"
#include "led_strip.h"
#include "pins.h"

APP_LOG_MODULE(hal_led);

// On-board WS2812 pixel, driven through RMT.
static led_strip_handle_t s_strip;

int hal_led_init(void) {
    const led_strip_config_t strip_config = {
        .strip_gpio_num = PIN_LED_RGB,
        .max_leds = 1,
    };
    const led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000,
    };
    esp_err_t err = led_strip_new_rmt_device(&strip_config, &rmt_config, &s_strip);
    if (err != ESP_OK) {
        APP_LOGE("led_strip init failed: %s", esp_err_to_name(err));
        s_strip = NULL;
        return HAL_ERR_NODEV;
    }
    return HAL_OK;
}

int hal_led_set_rgb(uint8_t r, uint8_t g, uint8_t b) {
    if (s_strip == NULL) return HAL_ERR_NODEV;
    esp_err_t err = (r | g | b) ? led_strip_set_pixel(s_strip, 0, r, g, b) : led_strip_clear(s_strip);
    if (err == ESP_OK) err = led_strip_refresh(s_strip);
    return err == ESP_OK ? HAL_OK : HAL_ERR_IO;
}
