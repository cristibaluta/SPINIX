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
#define CLEAR_WAIT_MS    2000

// The open track file; guarded by s_lock, as storage_clear_track() runs in another task.
static hal_mutex_t s_lock;
static int s_file = -1;  // negative: recording off
static track_line_t s_track;
static unsigned int s_unsynced;

void storage_init(void) {
    hal_mutex_init(&s_lock);
}

int storage_clear_track(void) {
    if (hal_mutex_lock(&s_lock, CLEAR_WAIT_MS) != HAL_OK) return HAL_ERR_TIMEOUT;
    int err = HAL_ERR_NODEV;
    if (s_file >= 0) {
        hal_fs_close(s_file);
        err = hal_fs_remove(TRACK_FILE);
        if (err == HAL_ERR_NOT_FOUND) err = HAL_OK;
        s_file = hal_fs_open(TRACK_FILE, HAL_FS_APPEND);
        if (s_file < 0) {
            APP_LOGE("reopen %s failed (%s), recording stopped", TRACK_FILE, hal_err_str(s_file));
            if (err == HAL_OK) err = s_file;
        }
        track_line_reset(&s_track);  // the new file starts with a full line
        s_unsynced = 0;
    }
    hal_mutex_unlock(&s_lock);
    if (err == HAL_OK) APP_LOGI("track cleared");
    return err;
}

void storage_stop(void) {
    if (hal_mutex_lock(&s_lock, CLEAR_WAIT_MS) != HAL_OK) return;
    if (s_file >= 0) {
        hal_fs_close(s_file);
        s_file = -1;
        APP_LOGI("recording stopped");
    }
    hal_mutex_unlock(&s_lock);
}

// Appends one line. Called with s_lock held.
static void record(const bike_data_t *d) {
    if (s_file < 0) return;
    char line[TRACK_LINE_MAX];
    size_t len = track_line_encode(&s_track, d, line, sizeof(line));
    if (len == 0 || hal_fs_write(s_file, line, len) != (int)len) {
        APP_LOGE("write failed");
        track_line_reset(&s_track);
    }
    if (++s_unsynced >= SYNC_EVERY_LINES) {
        s_unsynced = 0;
        int err = hal_fs_sync(s_file);
        if (err != HAL_OK) {
            APP_LOGE("sync failed: %s", hal_err_str(err));
        }
    }
}

void task_storage(void *params) {
    APP_LOGI("------- init task storage");

    int err = hal_fs_init();
    if (err != HAL_OK) {
        APP_LOGW("no data flash (%s), track recording disabled", hal_err_str(err));
        hal_task_exit();
        return;
    }

    hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
    s_file = hal_fs_open(TRACK_FILE, HAL_FS_APPEND);
    track_line_reset(&s_track);  // each boot starts with a full line
    hal_mutex_unlock(&s_lock);
    if (s_file < 0) {
        APP_LOGE("open %s failed (%s), task exiting", TRACK_FILE, hal_err_str(s_file));
        hal_task_exit();
        return;
    }
    APP_LOGI("recording to %s", TRACK_FILE);

    while (1) {
        bike_data_t d = data_get_snapshot();
        hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
        record(&d);
        hal_mutex_unlock(&s_lock);
        hal_sleep_ms(1000);
    }
}
