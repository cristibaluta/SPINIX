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
#include "spinix_broadcast.h"
#include "task_rgb_led.h"
#include "task_storage.h"
#include "track_line.h"
#include "version.h"

APP_LOG_MODULE(ble);

#define DEVICE_NAME   "spn-t"
#define MAX_CMD_LEN   64
#define MAX_CHUNK_LEN 256  // largest value we build; the MTU may allow less
#define BATTERY_LINE_MAX 32
#define LIVE_PERIOD_US 1000000
// Every STATUS_EVERY live periods one of them broadcasts the status packet instead of
// the ride one. The first comes after STATUS_FIRST, once the sensors have been read.
#define STATUS_EVERY 30
#define STATUS_FIRST 5
// Testing without a GPS module: broadcast a random timestamp instead of the GPS time.
// Set to 0 once a GPS is fitted.
#define BROADCAST_FAKE_TIME 1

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

// One connection at a time; written in the BLE stack's context.
static volatile hal_ble_conn_t s_conn;
static volatile bool s_connected;

static void on_conn(hal_ble_conn_t conn, bool connected) {
    APP_LOGI("%s (conn %u)", connected ? "connected" : "disconnected", conn);
    if (connected) {
        s_conn = conn;
        s_connected = true;
    } else if (conn == s_conn) {
        s_connected = false;
    }
    rgb_led_phone_connected(s_connected);
}

bool ble_phone_connected(void) {
    return s_connected;
}

// Sends the current values as one track line. The first line after the phone
// subscribes, or after a failed send, has every value.
static void send_live(void) {
    static track_line_t live;
    static bool warned;  // once per connection
    hal_ble_conn_t conn = s_conn;
    if (!s_connected || !hal_ble_subscribed(conn)) {
        track_line_reset(&live);
        if (!s_connected) warned = false;
        return;
    }

    bike_data_t d = data_get_snapshot();
    char line[TRACK_LINE_MAX];
    size_t len = track_line_encode(&live, &d, line, sizeof(line));
    if (len == 0 || len > hal_ble_max_payload(conn)) {
        if (!warned) {
            APP_LOGW("live line of %u bytes doesn't fit the MTU", (unsigned)len);
            warned = true;
        }
        track_line_reset(&live);
    } else if (hal_ble_send(conn, (const uint8_t *)line, len) != HAL_OK) {
        track_line_reset(&live);
    }
}

static uint16_t whole_meters_u16(float m) {
    return m <= 0.0f ? 0 : m >= (float)UINT16_MAX ? UINT16_MAX : (uint16_t)m;
}

#if BROADCAST_FAKE_TIME
// xorshift32: a test value, not for anything secret.
static uint32_t fake_time(void) {
    static uint32_t x;
    if (x == 0) x = (uint32_t)hal_now_us() | 1u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}
#endif

// Puts the current values in the broadcast that SpinRX listens to (no connection).
static void broadcast_live(void) {
    static bool warned;
    static unsigned period;
    bool status = period++ % STATUS_EVERY == STATUS_FIRST;
    bike_data_t d = data_get_snapshot();
    bool time_ok = d.time_valid && d.time_unix_s > 0 && d.time_unix_s <= (int64_t)UINT32_MAX;
    uint32_t time_unix_s = time_ok ? (uint32_t)d.time_unix_s : 0;  // GPS time
#if BROADCAST_FAKE_TIME
    time_unix_s = fake_time();
    time_ok = true;
#endif
    // The encoder sends only the fields of the packet type
    spinix_broadcast_t b = {
        .type = status ? SPINIX_BC_STATUS : SPINIX_BC_RIDE,
        .flags = (d.gps_valid ? SPINIX_BC_F_GPS : 0) | (time_ok ? SPINIX_BC_F_TIME : 0) |
                 (d.env_valid ? SPINIX_BC_F_ENV : 0) | (d.baro_valid ? SPINIX_BC_F_BARO : 0) |
                 (d.heart_rate > 0 ? SPINIX_BC_F_HR : 0) |
                 (d.battery_valid ? SPINIX_BC_F_BATTERY : 0),
        .wheel_speed_kmh = d.wheel_speed_kmh,
        .cadence_rpm = d.cadence_rpm,
        .gps_speed_kmh = d.gps_speed_kmh,
        .altitude_m = d.altitude_m,
        .temperature_c = d.temperature_c,
        .humidity_pct = d.humidity_pct,
        .pressure_hpa = d.pressure_hpa,
        .heart_rate = d.heart_rate,
        .time_unix_s = time_unix_s,
        .distance_m = d.distance_m > 0.0f ? (uint32_t)d.distance_m : 0,
        .ascent_m = whole_meters_u16(d.ascent_m),
        .descent_m = whole_meters_u16(d.descent_m),
        .battery_percent = d.battery_percent,
        .battery_state = d.battery_state == BATTERY_CHARGING ? SPINIX_BC_BATTERY_CHARGING
                         : d.battery_state == BATTERY_FULL   ? SPINIX_BC_BATTERY_FULL
                                                             : SPINIX_BC_BATTERY_DISCHARGING,
    };
    uint8_t ad[SPINIX_BC_AD_MAX];
    size_t len = spinix_broadcast_encode(&b, ad, sizeof(ad));
    int err = hal_ble_broadcast_set(ad, len);
    if (err != HAL_OK && !warned) {
        APP_LOGW("broadcast not updated: %s", hal_err_str(err));
    }
    warned = err != HAL_OK;
}

static bool send_text(hal_ble_conn_t conn, const char *text) {
    return hal_ble_send(conn, (const uint8_t *)text, strlen(text)) == HAL_OK;
}

static void send_wheel(hal_ble_conn_t conn) {
    char reply[24];
    if (ble_protocol_wheel_reply(app_settings_get_wheel_diameter(), reply, sizeof(reply)) == 0) return;
    if (!send_text(conn, reply)) {
        APP_LOGW("wheel reply not sent (not subscribed?)");
    }
}

static bool send_battery(hal_ble_conn_t conn, char line[BATTERY_LINE_MAX]) {
    bike_data_t d = data_get_snapshot();
    return ble_protocol_battery_reply(&d, line, BATTERY_LINE_MAX) > 0 && send_text(conn, line);
}

// Sends the battery line after the phone subscribes and whenever it changes.
static void send_battery_changes(void) {
    static char sent[BATTERY_LINE_MAX];  // last one the phone got
    hal_ble_conn_t conn = s_conn;
    if (!s_connected || !hal_ble_subscribed(conn)) {
        sent[0] = '\0';
        return;
    }
    bike_data_t d = data_get_snapshot();
    char line[BATTERY_LINE_MAX];
    if (ble_protocol_battery_reply(&d, line, sizeof(line)) == 0 || strcmp(line, sent) == 0) return;
    if (send_text(conn, line)) {
        memcpy(sent, line, sizeof(sent));
    }
}

// Sends BEGIN, the recorded track as whole lines packed into each value, then END.
// Stops without END if a send fails (the phone disconnected or didn't ack).
static void send_track(hal_ble_conn_t conn) {
    if (!hal_ble_subscribed(conn)) {
        APP_LOGW("track requested before subscribing");
        return;
    }
    size_t max = hal_ble_max_payload(conn);
    if (max > MAX_CHUNK_LEN) max = MAX_CHUNK_LEN;

    int file = hal_fs_open(TRACK_FILE, HAL_FS_READ);
    if (file < 0 && file != HAL_ERR_NOT_FOUND) {
        APP_LOGE("can't open %s: %s", TRACK_FILE, hal_err_str(file));
    }

    static char buf[MAX_CHUNK_LEN];
    size_t len = 0;
    unsigned int chunks = 0;
    bool eof = false;
    bool skipping = false;  // inside a line longer than one value
    bool ok = send_text(conn, BLE_PROTOCOL_BEGIN);

    while (ok && file >= 0 && !(eof && len == 0)) {
        // Fill the buffer so each value carries as many lines as fit.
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
            if (hal_ble_send(conn, (const uint8_t *)buf + start, whole) != HAL_OK) {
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

    if (ok && send_text(conn, BLE_PROTOCOL_END)) {
        APP_LOGI("track sent: %u values", chunks);
    } else {
        APP_LOGW("track transfer aborted after %u values", chunks);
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
    int64_t next_live_us = hal_now_us() + LIVE_PERIOD_US;
    while (1) {
        int64_t wait_us = next_live_us - hal_now_us();
        uint32_t wait_ms = wait_us > 0 ? (uint32_t)((wait_us + 999) / 1000) : 0;
        if (hal_queue_receive(&cmd_queue, &msg, wait_ms) != HAL_OK) {
            if (hal_now_us() < next_live_us) continue;
            send_live();
            send_battery_changes();
            broadcast_live();
            next_live_us += LIVE_PERIOD_US;
            if (next_live_us < hal_now_us()) {
                next_live_us = hal_now_us() + LIVE_PERIOD_US;  // fell behind (track transfer)
            }
            continue;
        }

        ble_cmd_t cmd = ble_protocol_parse(msg.data, msg.len);
        switch (cmd.type) {
        case BLE_CMD_GET_TRACK:
            APP_LOGI("track requested");
            send_track(msg.conn);
            break;
        case BLE_CMD_CLEAR_TRACK:
            APP_LOGI("track clear requested");
            if (!send_text(msg.conn, storage_clear_track() == HAL_OK ? BLE_PROTOCOL_CLEAR_OK
                                                                    : BLE_PROTOCOL_CLEAR_FAILED)) {
                APP_LOGW("clear reply not sent (not subscribed?)");
            }
            break;
        case BLE_CMD_GET_VERSION:
            if (!send_text(msg.conn, BLE_PROTOCOL_VERSION_PREFIX FIRMWARE_VERSION "\n")) {
                APP_LOGW("version reply not sent (not subscribed?)");
            }
            break;
        case BLE_CMD_GET_WHEEL:
            send_wheel(msg.conn);
            break;
        case BLE_CMD_SET_WHEEL:
            app_settings_set_wheel_diameter(cmd.wheel_diameter_m);
            send_wheel(msg.conn);
            break;
        case BLE_CMD_SET_LED:
            g_led_color = cmd.led_color;
            break;
        case BLE_CMD_GET_BATTERY: {
            char line[BATTERY_LINE_MAX];
            if (!send_battery(msg.conn, line)) {
                APP_LOGW("battery reply not sent (not subscribed?)");
            }
            break;
        }
        case BLE_CMD_UNKNOWN:
        default:
            APP_LOGW("unknown command: %.*s", msg.len, (const char *)msg.data);
            break;
        }
    }
}
