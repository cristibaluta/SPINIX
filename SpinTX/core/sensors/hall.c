#include "hall.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "HALL";

// 64-bit reads/writes are not atomic on a 32-bit CPU, so the ISR and the task
// must not access the timestamps at the same time.
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

static void IRAM_ATTR hall_isr_handler(void *arg) {
    hall_sensor_t *sensor = (hall_sensor_t *)arg;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL_ISR(&s_lock);
    if (sensor->last_pulse_time > 0) {
        sensor->interval_us = now - sensor->last_pulse_time;
    }
    sensor->last_pulse_time = now;
    portEXIT_CRITICAL_ISR(&s_lock);
}

bool hall_sensor_init(hall_sensor_t *sensor, int pin) {
    sensor->pin = pin;
    sensor->last_pulse_time = 0;
    sensor->interval_us = 0;

    if (pin < 0) {
        ESP_LOGW(TAG, "no pin assigned, sensor disabled");
        return false;
    }

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << pin),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    esp_err_t err = gpio_config(&io_conf);
    if (err == ESP_OK) {
        err = gpio_isr_handler_add(pin, hall_isr_handler, sensor);  // pass sensor as arg
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "pin %d init failed: %s", pin, esp_err_to_name(err));
        sensor->pin = -1;
        return false;
    }
    return true;
}

bool hall_sensor_get_interval_us(hall_sensor_t *sensor, int64_t timeout_us, int64_t *interval_us) {
    if (sensor->pin < 0) return false;

    portENTER_CRITICAL(&s_lock);
    int64_t last = sensor->last_pulse_time;
    int64_t interval = sensor->interval_us;
    portEXIT_CRITICAL(&s_lock);

    if (last == 0 || interval <= 0) return false;
    if ((esp_timer_get_time() - last) > timeout_us) return false;

    *interval_us = interval;
    return true;
}