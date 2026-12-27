#include "task_buttons.h"

#include "hal_gpio.h"
#include "hal_log.h"
#include "hal_os.h"

APP_LOG_MODULE(buttons);

#define POLL_MS 100

void task_buttons(void *params) {
    APP_LOGI("------- init task buttons");

    int err = hal_gpio_input_init(HAL_PIN_BUTTON);
    if (err != HAL_OK) {
        APP_LOGW("no button (%s), task exiting", hal_err_str(err));
        hal_task_exit();
        return;
    }

    bool was_pressed = false;
    while (1) {
        bool pressed = hal_gpio_read(HAL_PIN_BUTTON) == 1;
        if (pressed && !was_pressed) {
            APP_LOGI("button press");
        }
        was_pressed = pressed;
        hal_sleep_ms(POLL_MS);
    }
}
