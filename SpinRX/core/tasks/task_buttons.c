#include "task_buttons.h"

#include "hal_gpio.h"
#include "hal_log.h"
#include "hal_os.h"
#include "task_display.h"
#include "task_receiver.h"

APP_LOG_MODULE(buttons);

#define POLL_MS       20
#define DEBOUNCE_MS   40
#define LONG_PRESS_MS 2000

// Short press: hide the phone notification, or next layout. Long press (held 2 s):
// unbind from SpinTX and search again.
void task_buttons(void *params) {
    (void)params;
    int err = hal_gpio_input_init(HAL_PIN_BUTTON);
    if (err != HAL_OK) {
        APP_LOGW("no button (%s), task exiting", hal_err_str(err));
        hal_task_exit();
        return;
    }

    uint32_t held_ms = 0;
    bool long_done = false;
    while (1) {
        if (hal_gpio_read(HAL_PIN_BUTTON) == 1) {
            held_ms += POLL_MS;
            if (held_ms >= LONG_PRESS_MS && !long_done) {
                long_done = true;  // fires while still held, so the user knows when to let go
                receiver_unbind();
            }
        } else {
            if (held_ms >= DEBOUNCE_MS && !long_done) {
                display_button_pressed();
            }
            held_ms = 0;
            long_done = false;
        }
        hal_sleep_ms(POLL_MS);
    }
}
