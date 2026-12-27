#include "task_rgb_led.h"

#include "data.h"
#include "hal_led.h"
#include "hal_log.h"
#include "hal_os.h"

APP_LOG_MODULE(rgb_led);

volatile led_color_t g_led_color = LED_COLOR_NONE;

void task_rgb_led(void *params) {
    int err = hal_led_init();
    if (err != HAL_OK) {
        APP_LOGW("no status LED (%s), task exiting", hal_err_str(err));
        hal_task_exit();
        return;
    }

    led_color_t current_color = LED_COLOR_NONE;

    while (1) {
        if (g_led_color != current_color) {
            current_color = g_led_color;
            switch (current_color) {
                case LED_COLOR_RED:
                    hal_led_set_rgb(255, 0, 0);
                    break;
                case LED_COLOR_GREEN:
                    hal_led_set_rgb(0, 255, 0);
                    break;
                case LED_COLOR_BLUE:
                    hal_led_set_rgb(0, 0, 255);
                    break;
                case LED_COLOR_NONE:
                    hal_led_set_rgb(0, 0, 0);
                    break;
            }
        }
        hal_sleep_ms(500);
    }
}
