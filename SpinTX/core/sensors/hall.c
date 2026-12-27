#include "hall.h"

#include "hal_log.h"
#include "hal_os.h"

APP_LOG_MODULE(hall);

static void HAL_ISR_ATTR hall_isr(hal_pin_t pin, void *ctx) {
    (void)pin;
    hall_sensor_t *sensor = ctx;
    int64_t now = hal_now_us();
    // 64-bit reads/writes are not atomic on a 32-bit CPU, so the ISR and the task
    // must not access the timestamps at the same time.
    unsigned int key = hal_critical_enter();
    if (sensor->last_pulse_time > 0) {
        sensor->interval_us = now - sensor->last_pulse_time;
    }
    sensor->last_pulse_time = now;
    sensor->pulses++;
    hal_critical_exit(key);
}

bool hall_sensor_init(hall_sensor_t *sensor, hal_pin_t pin) {
    sensor->last_pulse_time = 0;
    sensor->interval_us = 0;
    sensor->pulses = 0;
    sensor->enabled = false;

    int err = hal_gpio_input_init(pin);
    if (err == HAL_OK) {
        err = hal_gpio_irq_enable(pin, HAL_EDGE_TO_ACTIVE, hall_isr, sensor);
    }
    if (err == HAL_ERR_NODEV) {
        APP_LOGW("pin %d not connected, sensor disabled", (int)pin);
        return false;
    }
    if (err != HAL_OK) {
        APP_LOGE("pin %d init failed: %s", (int)pin, hal_err_str(err));
        return false;
    }
    sensor->enabled = true;
    return true;
}

bool hall_sensor_get_interval_us(hall_sensor_t *sensor, int64_t timeout_us, int64_t *interval_us) {
    if (!sensor->enabled) return false;

    unsigned int key = hal_critical_enter();
    int64_t last = sensor->last_pulse_time;
    int64_t interval = sensor->interval_us;
    hal_critical_exit(key);

    if (last == 0 || interval <= 0) return false;
    if ((hal_now_us() - last) > timeout_us) return false;

    *interval_us = interval;
    return true;
}

uint32_t hall_sensor_pulses(const hall_sensor_t *sensor) {
    return sensor->pulses;  // 32-bit: a single, atomic read
}
