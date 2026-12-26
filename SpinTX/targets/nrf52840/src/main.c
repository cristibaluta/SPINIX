#include "hal_led.h"
#include "hal_log.h"
#include "hal_os.h"
#include "platform.h"
#include "sensors.h"

APP_LOG_MODULE(main);

int main(void)
{
    platform_init();

    if (hal_led_init() != HAL_OK) {
        APP_LOGW("no status LED");
    }
    uint32_t found = sensors_init();
    APP_LOGI("sensors: env %s, baro %s",
             (found & SENSOR_ENV) ? "yes" : "no",
             (found & SENSOR_BARO) ? "yes" : "no");

    // Bring-up loop until the app tasks are ported: blink green and log sensor readings.
    bool on = false;
    for (;;) {
        on = !on;
        hal_led_set_rgb(0, on ? 255 : 0, 0);

        float t, h, p;
        if (sensors_env_read(&t, &h) == HAL_OK) {
            APP_LOGI("temp %.1f C, humidity %.1f %%", (double)t, (double)h);
        }
        if (sensors_baro_read(&p) == HAL_OK) {
            APP_LOGI("pressure %.1f hPa", (double)p);
        }
        hal_sleep_ms(1000);
    }
    return 0;
}
