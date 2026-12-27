#include "task_storage.h"

#include <stdio.h>

#include "data.h"
#include "hal_fs.h"
#include "hal_log.h"
#include "hal_os.h"

APP_LOG_MODULE(storage);

// Lines written since the last sync are lost on power loss and not yet visible to
// readers (BLE track transfer).
#define SYNC_EVERY_LINES 10

void task_storage(void *params) {
    APP_LOGI("------- init task storage");

    int err = hal_fs_init();
    if (err != HAL_OK) {
        APP_LOGW("no data flash (%s), track recording disabled", hal_err_str(err));
        hal_task_exit();
        return;
    }

    int file = hal_fs_open(TRACK_FILE, HAL_FS_APPEND);
    if (file < 0) {
        APP_LOGE("open %s failed (%s), task exiting", TRACK_FILE, hal_err_str(file));
        hal_task_exit();
        return;
    }
    APP_LOGI("recording to %s", TRACK_FILE);

    unsigned int unsynced = 0;
    while (1) {
        bike_data_t d = data_get_snapshot();

        char line[128];
        int len = snprintf(line, sizeof(line),
                           "%.6f,%.6f,%.1f,%.1f,%.1f,%u,%lu\n",
                           (double)d.lat, (double)d.lon,
                           (double)d.altitude,
                           (double)d.gps_speed_kmh,
                           (double)d.wheel_speed_kmh,
                           d.cadence,
                           (unsigned long)d.timestamp);

        if (len > 0 && len < (int)sizeof(line) && hal_fs_write(file, line, len) != len) {
            APP_LOGE("write failed");
        }
        if (++unsynced >= SYNC_EVERY_LINES) {
            unsynced = 0;
            err = hal_fs_sync(file);
            if (err != HAL_OK) {
                APP_LOGE("sync failed: %s", hal_err_str(err));
            }
        }

        hal_sleep_ms(1000);
    }
}
