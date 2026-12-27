#include "task_weather.h"

#include "data.h"
#include "hal_log.h"
#include "hal_os.h"
#include "sensor_status.h"
#include "sensors.h"

APP_LOG_MODULE(weather);

#define PERIOD_MS 1000

// Owns the environment sensors: temperature, humidity and pressure.
void task_weather(void *params) {
    APP_LOGI("------- init weather task");

    uint32_t present = sensors_init();
    sensor_status_report(SENSOR_STATUS_ENV, present & SENSOR_ENV);
    sensor_status_report(SENSOR_STATUS_BARO, present & SENSOR_BARO);
    if (present == 0) {
        APP_LOGW("no environment sensors, task exiting");
        hal_task_exit();
        return;
    }

    while (1) {
        float temp_c, humidity_pct, pressure_hpa;
        int err;

        if (present & SENSOR_ENV) {
            err = sensors_env_read(&temp_c, &humidity_pct);
            if (err == HAL_OK) {
                APP_LOGI("temperature %.1f C, humidity %.1f %%", (double)temp_c, (double)humidity_pct);
                data_set_temperature(temp_c, humidity_pct);
            } else {
                APP_LOGE("temperature/humidity read failed: %s", hal_err_str(err));
                data_clear_temperature();
            }
        }

        if (present & SENSOR_BARO) {
            err = sensors_baro_read(&pressure_hpa);
            if (err == HAL_OK) {
                APP_LOGI("pressure %.2f hPa", (double)pressure_hpa);
                data_set_barometer(pressure_hpa);
            } else {
                APP_LOGE("pressure read failed: %s", hal_err_str(err));
                data_clear_barometer();
            }
        }

        hal_sleep_ms(PERIOD_MS);
    }
}
