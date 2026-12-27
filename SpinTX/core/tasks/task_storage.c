#include "task_storage.h"

#include "data.h"
#include "hal_fs.h"
#include "hal_log.h"
#include "hal_os.h"
#include "track_line.h"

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

    static track_line_t track;
    track_line_reset(&track);  // each boot starts with a full line
    unsigned int unsynced = 0;
    while (1) {
        bike_data_t d = data_get_snapshot();

        char line[TRACK_LINE_MAX];
        size_t len = track_line_encode(&track, &d, line, sizeof(line));
        if (len == 0 || hal_fs_write(file, line, len) != (int)len) {
            APP_LOGE("write failed");
            track_line_reset(&track);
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
