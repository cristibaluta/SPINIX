#include "hal_ble.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "hal_log.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

APP_LOG_MODULE(hal_ble);

// NimBLE host. One connection at a time: advertising restarts when it ends.

// 25AE14xx-05D3-4C5B-8281-93D4E07420CF, little-endian.
#define SPINTX_UUID(n) \
    BLE_UUID128_INIT(0xcf, 0x20, 0x74, 0xe0, 0xd4, 0x93, 0x81, 0x82, 0x5b, 0x4c, 0xd3, 0x05, n, 0x14, 0xae, 0x25)

#define INDICATE_TIMEOUT_MS 35000  // the stack itself gives up after the 30 s ATT timeout
// Notifications wait in host mbufs until the controller takes them; when the pool is
// exhausted (long track transfer) NimBLE returns ENOMEM and the caller retries.
#define NOTIFY_RETRY_MS 10
#define NOTIFY_RETRIES 300

static const ble_uuid128_t svc_uuid = SPINTX_UUID(0x41);
static const ble_uuid128_t chr_uuid = SPINTX_UUID(0x42);

static hal_ble_rx_cb_t rx_cb;
static hal_ble_conn_cb_t conn_cb;
static uint16_t val_handle;
static uint8_t own_addr_type;

// Single connection, so one set of subscription flags and one indication in flight.
static volatile bool notify_enabled;
static volatile bool indicate_enabled;
static volatile uint16_t pending_conn = BLE_HS_CONN_HANDLE_NONE;
static volatile int pending_result;
static StaticSemaphore_t indicate_done_buf;
static SemaphoreHandle_t indicate_done;

static int on_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg) {
    (void)attr;
    (void)arg;
    static uint8_t buf[BLE_ATT_ATTR_MAX_LEN];  // host task only

    switch (ctxt->op) {
    case BLE_GATT_ACCESS_OP_READ_CHR:
        return 0;  // empty value: data goes out as notifications/indications
    case BLE_GATT_ACCESS_OP_WRITE_CHR: {
        uint16_t len;
        if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf), &len) != 0) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        rx_cb(conn, buf, len);
        return 0;
    }
    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}

static const struct ble_gatt_svc_def services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]){
            {
                .uuid = &chr_uuid.u,
                .access_cb = on_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_NOTIFY |
                         BLE_GATT_CHR_F_INDICATE,
                .val_handle = &val_handle,
            },
            {0},
        },
    },
    {0},
};

static void finish_indication(int result) {
    pending_result = result;
    pending_conn = BLE_HS_CONN_HANDLE_NONE;
    xSemaphoreGive(indicate_done);
}

static void advertise(void);

static int on_gap_event(struct ble_gap_event *event, void *arg) {
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            conn_cb(event->connect.conn_handle, true);
        } else {
            advertise();
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        notify_enabled = false;
        indicate_enabled = false;
        if (pending_conn == event->disconnect.conn.conn_handle) {
            finish_indication(HAL_ERR_NODEV);
        }
        conn_cb(event->disconnect.conn.conn_handle, false);
        advertise();
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;

    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == val_handle) {
            notify_enabled = event->subscribe.cur_notify;
            indicate_enabled = event->subscribe.cur_indicate;
        }
        break;

    case BLE_GAP_EVENT_MTU:
        APP_LOGI("MTU %u", event->mtu.value);
        break;

    case BLE_GAP_EVENT_NOTIFY_TX:
        // Indications report 0 when sent, then EDONE (acked) or an error.
        if (event->notify_tx.indication && event->notify_tx.status != 0 &&
            event->notify_tx.conn_handle == pending_conn) {
            finish_indication(event->notify_tx.status == BLE_HS_EDONE ? HAL_OK : HAL_ERR_TIMEOUT);
        }
        break;

    default:
        break;
    }
    return 0;
}

static void advertise(void) {
    // Advertising data: flags + service UUID (3 + 18 of 31 bytes). Name in the scan response.
    struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .uuids128 = &svc_uuid,
        .num_uuids128 = 1,
        .uuids128_is_complete = 1,
    };
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        APP_LOGE("adv data: %d", rc);
        return;
    }

    const char *name = ble_svc_gap_device_name();
    struct ble_hs_adv_fields rsp = {
        .name = (const uint8_t *)name,
        .name_len = (uint8_t)strlen(name),
        .name_is_complete = 1,
    };
    rc = ble_gap_adv_rsp_set_fields(&rsp);
    if (rc != 0) {
        APP_LOGE("scan response: %d", rc);
        return;
    }

    struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
    };
    rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &params, on_gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        APP_LOGE("advertising start: %d", rc);
    }
}

static void on_sync(void) {
    int rc = ble_hs_util_ensure_addr(0);
    if (rc == 0) rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0) {
        APP_LOGE("no usable address: %d", rc);
        return;
    }
    advertise();
}

static void on_reset(int reason) {
    APP_LOGW("host reset: %d", reason);
}

static void host_task(void *param) {
    (void)param;
    nimble_port_run();  // returns only after nimble_port_stop()
    nimble_port_freertos_deinit();
}

int hal_ble_init(const char *device_name, hal_ble_rx_cb_t on_rx, hal_ble_conn_cb_t on_conn) {
    if (device_name == NULL || on_rx == NULL || on_conn == NULL) return HAL_ERR_INVALID;
    rx_cb = on_rx;
    conn_cb = on_conn;
    indicate_done = xSemaphoreCreateBinaryStatic(&indicate_done_buf);

    if (nimble_port_init() != ESP_OK) return HAL_ERR_IO;
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_gatts_count_cfg(services) != 0 || ble_gatts_add_svcs(services) != 0) return HAL_ERR_IO;
    if (ble_svc_gap_device_name_set(device_name) != 0) return HAL_ERR_INVALID;

    nimble_port_freertos_init(host_task);
    return HAL_OK;
}

bool hal_ble_subscribed(hal_ble_conn_t conn) {
    return ble_att_mtu(conn) != 0 && (notify_enabled || indicate_enabled);
}

static int map_rc(int rc) {
    return rc == BLE_HS_ENOTCONN ? HAL_ERR_NODEV : HAL_ERR_IO;
}

static int indicate(hal_ble_conn_t conn, const uint8_t *data, size_t len) {
    struct os_mbuf *om = ble_hs_mbuf_from_flat(data, (uint16_t)len);
    if (om == NULL) return HAL_ERR_NO_SPACE;

    xSemaphoreTake(indicate_done, 0);  // drop a stale completion
    pending_conn = conn;
    int rc = ble_gatts_indicate_custom(conn, val_handle, om);  // consumes om
    if (rc != 0) {
        pending_conn = BLE_HS_CONN_HANDLE_NONE;
        return map_rc(rc);
    }
    if (xSemaphoreTake(indicate_done, pdMS_TO_TICKS(INDICATE_TIMEOUT_MS)) != pdTRUE) {
        pending_conn = BLE_HS_CONN_HANDLE_NONE;
        return HAL_ERR_TIMEOUT;
    }
    return pending_result;
}

static int notify(hal_ble_conn_t conn, const uint8_t *data, size_t len) {
    for (int tries = 0;; tries++) {
        struct os_mbuf *om = ble_hs_mbuf_from_flat(data, (uint16_t)len);
        int rc = om ? ble_gatts_notify_custom(conn, val_handle, om) : BLE_HS_ENOMEM;  // consumes om
        if (rc == 0) return HAL_OK;
        if (rc != BLE_HS_ENOMEM) return map_rc(rc);
        if (tries == NOTIFY_RETRIES) return HAL_ERR_NO_SPACE;
        vTaskDelay(pdMS_TO_TICKS(NOTIFY_RETRY_MS));
    }
}

int hal_ble_send(hal_ble_conn_t conn, const uint8_t *data, size_t len) {
    if (len == 0 || len > hal_ble_max_payload(conn)) return HAL_ERR_INVALID;
    if (indicate_enabled) return indicate(conn, data, len);
    if (notify_enabled) return notify(conn, data, len);
    return HAL_ERR_INVALID;
}

size_t hal_ble_max_payload(hal_ble_conn_t conn) {
    uint16_t mtu = ble_att_mtu(conn);  // 0 if not connected
    return mtu > 3 ? mtu - 3u : 0;
}
