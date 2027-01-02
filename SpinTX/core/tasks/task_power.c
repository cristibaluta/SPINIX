#include "task_power.h"

#include "data.h"
#include "hal_log.h"
#include "hal_os.h"
#include "hal_power.h"
#include "task_ble.h"
#include "task_storage.h"

APP_LOG_MODULE(power);

// Deep sleep after this long without motion, wheel or crank turning, phone connection
// or USB power. Moving the bike wakes SpinTX up again (a restart).
#define SLEEP_AFTER_IDLE_S (10 * 60)
#define PERIOD_MS          1000

void task_power(void *params) {
    (void)params;

    int err = hal_power_init();
    if (err != HAL_OK) {
        APP_LOGI("no wake-up on motion (%s): deep sleep off", hal_err_str(err));
        hal_task_exit();
        return;
    }
    APP_LOGI("deep sleep after %d min idle, motion wakes up", SLEEP_AFTER_IDLE_S / 60);

    unsigned idle_s = 0;
    while (1) {
        hal_sleep_ms(PERIOD_MS);

        bike_data_t d = data_get_snapshot();
        bool moved = hal_power_moved();  // every time: it clears the motion flag
        bool usb = d.battery_valid && d.battery_state != BATTERY_DISCHARGING;
        // A bike on a home trainer hardly moves, but its wheel turns
        bool riding = d.wheel_speed_kmh > 0.0f || d.cadence_rpm > 0;
        if (moved || riding || usb || ble_phone_connected()) {
            idle_s = 0;
            continue;
        }
        if (++idle_s < SLEEP_AFTER_IDLE_S) continue;

        APP_LOGI("idle for %d min, going to deep sleep", SLEEP_AFTER_IDLE_S / 60);
        storage_stop();
        hal_sleep_ms(100);  // let the log out
        hal_power_off();
    }
}
