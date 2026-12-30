#include "task_battery.h"

#include "battery.h"
#include "data.h"
#include "hal_battery.h"
#include "hal_log.h"
#include "hal_os.h"

APP_LOG_MODULE(battery);

#define PERIOD_MS 1000

// Owns the battery level and charging state.
void task_battery(void *params) {
    (void)params;

    int err = hal_battery_init();
    if (err != HAL_OK) {
        APP_LOGI("no battery monitoring: %s", hal_err_str(err));
        hal_task_exit();
        return;
    }

    static const char *const state_names[] = {"discharging", "charging", "full"};
    battery_t battery = {0};
    bool logged = false;
    battery_state_t logged_state = BATTERY_DISCHARGING;

    while (1) {
        hal_battery_reading_t reading;
        err = hal_battery_read(&reading);
        if (err == HAL_OK) {
            battery_update(&battery, &reading);
        } else {
            APP_LOGE("battery read failed: %s", hal_err_str(err));
            battery.valid = false;
        }

        if (battery.valid) {
            data_set_battery(battery.percent, battery.state);
            if (!logged || battery.state != logged_state) {
                APP_LOGI("battery %u mV, %u %%, %s", (unsigned)reading.millivolts,
                         (unsigned)battery.percent, state_names[battery.state]);
                logged = true;
                logged_state = battery.state;
            }
        } else {
            data_clear_battery();
        }

        hal_sleep_ms(PERIOD_MS);
    }
}
