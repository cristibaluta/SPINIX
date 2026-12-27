#include "app.h"

#include "hal_ble.h"
#include "hal_log.h"
#include "hal_os.h"
#include "task_buttons.h"
#include "task_display.h"
#include "task_phone.h"
#include "task_receiver.h"
#include "version.h"

APP_LOG_MODULE(app);

#define BLE_NAME "spn-r"  // what the phone sees

// Stack sizes in bytes. Check real usage with hal_task_stack_unused().
#define STACK_DEFAULT 4096
#define STACK_DISPLAY 8192  // LVGL rendering + float formatting

HAL_TASK_DEFINE(s_receiver_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_phone_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_display_task, STACK_DISPLAY);
HAL_TASK_DEFINE(s_buttons_task, STACK_DEFAULT);

static const hal_ble_callbacks_t s_ble_callbacks = {
    .on_adv = receiver_on_adv,
    .on_phone = phone_on_link,
    .on_ancs_source = phone_on_ancs_source,
    .on_ancs_data = phone_on_ancs_data,
};

static void start(hal_task_t *task, const char *name, hal_task_fn_t fn, hal_prio_t prio) {
    int err = hal_task_start(task, name, fn, NULL, prio);
    if (err != HAL_OK) {
        APP_LOGE("task %s not started: %s", name, hal_err_str(err));
    }
}

void app_start(void) {
    APP_LOGI("SpinRX firmware %s", FIRMWARE_VERSION);
    receiver_init();
    phone_init();
    display_init();

    start(&s_receiver_task, "receiver", task_receiver, HAL_PRIO_NORMAL);
    start(&s_phone_task, "phone", task_phone, HAL_PRIO_NORMAL);
    start(&s_display_task, "display", task_display, HAL_PRIO_LOW);
    start(&s_buttons_task, "buttons", task_buttons, HAL_PRIO_NORMAL);

    // Last: its callbacks feed the tasks above
    int err = hal_ble_start(BLE_NAME, FIRMWARE_VERSION, &s_ble_callbacks);
    if (err != HAL_OK) {
        APP_LOGE("BLE not started: %s", hal_err_str(err));
    }
}
