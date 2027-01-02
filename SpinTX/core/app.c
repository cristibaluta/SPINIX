#include "app.h"

#include "data.h"
#include "hal_log.h"
#include "hal_os.h"
#include "app_settings.h"
#include "task_battery.h"
#include "task_ble.h"
#include "task_buttons.h"
#include "task_compass.h"
#include "task_gps.h"
#include "task_power.h"
#include "task_rgb_led.h"
#include "task_speed_cadence.h"
#include "task_storage.h"
#include "task_weather.h"
#include "version.h"

APP_LOG_MODULE(app);

// Stack sizes in bytes. Tasks that format floats need more than the SDK minimum.
// Check real usage with hal_task_stack_unused().
#define STACK_DEFAULT 4096
#define STACK_BLE     8192

HAL_TASK_DEFINE(s_gps_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_weather_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_buttons_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_ble_task, STACK_BLE);
HAL_TASK_DEFINE(s_led_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_speed_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_storage_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_battery_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_compass_task, STACK_DEFAULT);
HAL_TASK_DEFINE(s_power_task, STACK_DEFAULT);

static void start(hal_task_t *task, const char *name, hal_task_fn_t fn, hal_prio_t prio) {
    int err = hal_task_start(task, name, fn, NULL, prio);
    if (err != HAL_OK) {
        APP_LOGE("task %s not started: %s", name, hal_err_str(err));
    }
}

void app_start(void) {
    APP_LOGI("SpinTX firmware %s", FIRMWARE_VERSION);
    data_init();  // before any task touches the shared data
    app_settings_init();
    storage_init();

    start(&s_gps_task, "gps", task_gps, HAL_PRIO_NORMAL);
    start(&s_weather_task, "weather", task_weather, HAL_PRIO_NORMAL);
    start(&s_buttons_task, "buttons", task_buttons, HAL_PRIO_NORMAL);
    start(&s_ble_task, "ble", task_ble, HAL_PRIO_NORMAL);
    start(&s_led_task, "rgb_led", task_rgb_led, HAL_PRIO_NORMAL);
    start(&s_speed_task, "speed_cadence", task_speed_cadence, HAL_PRIO_NORMAL);
    start(&s_storage_task, "storage", task_storage, HAL_PRIO_LOW);
    start(&s_battery_task, "battery", task_battery, HAL_PRIO_LOW);
    start(&s_compass_task, "compass", task_compass, HAL_PRIO_LOW);
    start(&s_power_task, "power", task_power, HAL_PRIO_LOW);
}
