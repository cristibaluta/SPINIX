#include "task_ble.h"

#include <stdbool.h>
#include <string.h>

#include "app_settings.h"
#include "ble_protocol.h"
#include "hal_ble.h"
#include "data.h"
#include "hal_fs.h"
#include "hal_log.h"
#include "hal_os.h"
#include "task_storage.h"

APP_LOG_MODULE(ble);

#define DEVICE_NAME   "spn-t"
#define MAX_CMD_LEN   64
#define MAX_CHUNK_LEN 256  // largest indication we build; the MTU may allow less

typedef struct {
    hal_ble_conn_t conn;
    uint8_t len;
    uint8_t data[MAX_CMD_LEN];
} cmd_msg_t;

// Commands arrive in the BLE stack's context; they are handled here, in this task.
HAL_QUEUE_DEFINE(cmd_queue, sizeof(cmd_msg_t), 4);

static void on_rx(hal_ble_conn_t conn, const uint8_t *data, size_t len) {
    if (len > MAX_CMD_LEN) {
        APP_LOGW("command too long (%u bytes), dropped", (unsigned)len);
        return;
    }
    cmd_msg_t msg = {.conn = conn, .len = (uint8_t)len};
    memcpy(msg.data, data, len);
    if (hal_queue_send(&cmd_queue, &msg, 0) != HAL_OK) {
        APP_LOGW("command queue full, dropped");
    }
}

static void on_conn(hal_ble_conn_t conn, bool connected) {
    APP_LOGI("%s (conn %u)", connected ? "connected" : "disconnected", conn);
}

// Sends the recorded track as whole CSV lines packed into indications, then END.
// Stops without END if an indication fails (the phone disconnected or didn't ack).
static void send_track(hal_ble_conn_t conn) {
    size_t max = hal_ble_max_payload(conn);
    if (max == 0) return;
    if (max > MAX_CHUNK_LEN) max = MAX_CHUNK_LEN;

    int file = hal_fs_open(TRACK_FILE, HAL_FS_READ);
    if (file < 0 && file != HAL_ERR_NOT_FOUND) {
        APP_LOGE("can't open %s: %s", TRACK_FILE, hal_err_str(file));
    }

    static char buf[MAX_CHUNK_LEN];
    size_t len = 0;
    unsigned int chunks = 0;
    bool eof = false;
    bool skipping = false;  // inside a line longer than one indication
    bool ok = true;

    while (ok && file >= 0 && !(eof && len == 0)) {
        // Fill the buffer so each indication carries as many lines as fit.
        if (!eof && len < max) {
            int n = hal_fs_read(file, buf + len, max - len);
            if (n < 0) {
                APP_LOGE("read failed: %s", hal_err_str(n));
                ok = false;
                break;
            }
            if (n == 0) {
                eof = true;
            } else {
                len += (size_t)n;
                if (len < max) continue;
            }
        }

        size_t start = 0;  // bytes of buf consumed in this round
        if (skipping) {
            const char *nl = memchr(buf, '\n', len);
            start = nl ? (size_t)(nl - buf) + 1 : len;
            skipping = nl == NULL;
        }
        size_t whole = 0;
        if (start == 0 || eof) {  // after a skip, refill before sending
            whole = ble_protocol_whole_lines(buf + start, len - start);
        }
        if (whole > 0) {
            if (hal_ble_indicate(conn, (const uint8_t *)buf + start, whole) != HAL_OK) {
                ok = false;
                break;
            }
            chunks++;
            start += whole;
        } else if (eof) {
            start = len;  // unterminated last line: still being written
        } else if (len - start == max) {
            APP_LOGW("track line longer than %u bytes, skipped", (unsigned)max);
            skipping = true;
            start = len;
        }
        memmove(buf, buf + start, len - start);
        len -= start;
    }
    if (file >= 0) hal_fs_close(file);

    if (ok && hal_ble_indicate(conn, (const uint8_t *)BLE_PROTOCOL_END,
                               strlen(BLE_PROTOCOL_END)) == HAL_OK) {
        APP_LOGI("track sent: %u indications", chunks);
    } else {
        APP_LOGW("track transfer aborted after %u indications", chunks);
    }
}

void task_ble(void *param) {
    (void)param;

    int err = hal_queue_init(&cmd_queue);
    if (err == HAL_OK) err = hal_ble_init(DEVICE_NAME, on_rx, on_conn);
    if (err != HAL_OK) {
        APP_LOGE("BLE init failed: %s", hal_err_str(err));
        return;
    }
    APP_LOGI("advertising as %s", DEVICE_NAME);

    cmd_msg_t msg;
    while (1) {
        if (hal_queue_receive(&cmd_queue, &msg, HAL_WAIT_FOREVER) != HAL_OK) continue;

        ble_cmd_t cmd = ble_protocol_parse(msg.data, msg.len);
        switch (cmd.type) {
        case BLE_CMD_GET_TRACK:
            APP_LOGI("track requested");
            send_track(msg.conn);
            break;
        case BLE_CMD_SET_WHEEL:
            app_settings_set_wheel_diameter(cmd.wheel_diameter_m);
            break;
        case BLE_CMD_SET_LED:
            g_led_color = cmd.led_color;
            break;
        case BLE_CMD_UNKNOWN:
        default:
            APP_LOGW("unknown command: %.*s", msg.len, (const char *)msg.data);
            break;
        }
    }
}
