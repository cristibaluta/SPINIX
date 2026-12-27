#include <errno.h>
#include <string.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>

#include "hal_ble.h"
#include "hal_log.h"

APP_LOG_MODULE(hal_ble);

// Zephyr Bluetooth peripheral. hal_ble_conn_t is bt_conn_index(). Advertising restarts
// whenever a connection object is freed, so a central can always (re)connect.

#define SPINTX_UUID(n) BT_UUID_128_ENCODE(0x25ae1400 + (n), 0x05d3, 0x4c5b, 0x8281, 0x93d4e07420cf)

static const struct bt_uuid_128 svc_uuid = BT_UUID_INIT_128(SPINTX_UUID(0x41));
static const struct bt_uuid_128 chr_uuid = BT_UUID_INIT_128(SPINTX_UUID(0x42));

static hal_ble_rx_cb_t rx_cb;
static hal_ble_conn_cb_t conn_cb;

static struct bt_conn *conns[CONFIG_BT_MAX_CONN];
static struct k_spinlock conns_lock;

static ssize_t on_read(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                       uint16_t len, uint16_t offset) {
    return bt_gatt_attr_read(conn, attr, buf, len, offset, NULL, 0);  // empty: data goes out as notifications/indications
}

static ssize_t on_write(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf,
                        uint16_t len, uint16_t offset, uint8_t flags) {
    ARG_UNUSED(attr);
    ARG_UNUSED(flags);
    if (offset != 0) return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    if (rx_cb != NULL) rx_cb(bt_conn_index(conn), buf, len);
    return len;
}

BT_GATT_SERVICE_DEFINE(spintx_svc,
    BT_GATT_PRIMARY_SERVICE(&svc_uuid),
    BT_GATT_CHARACTERISTIC(&chr_uuid.uuid,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE | BT_GATT_CHRC_NOTIFY |
                               BT_GATT_CHRC_INDICATE,
                           BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, on_read, on_write, NULL),
    BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
);

#define CHR_VALUE_ATTR (&spintx_svc.attrs[2])

// Advertising data: flags + service UUID. Name in the scan response.
static const struct bt_data ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
    BT_DATA_BYTES(BT_DATA_UUID128_ALL, SPINTX_UUID(0x41)),
};

static void advertise(struct k_work *work) {
    ARG_UNUSED(work);

    const char *name = bt_get_name();
    const struct bt_data sd[] = {
        BT_DATA(BT_DATA_NAME_COMPLETE, name, strlen(name)),
    };

    int err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
    if (err != 0 && err != -EALREADY) {
        APP_LOGE("advertising start failed (%d)", err);
    }
}

static K_WORK_DEFINE(adv_work, advertise);

static void on_connected(struct bt_conn *conn, uint8_t err) {
    if (err != 0) return;  // advertising restarts from on_recycled
    uint8_t i = bt_conn_index(conn);
    K_SPINLOCK(&conns_lock) {
        conns[i] = bt_conn_ref(conn);
    }
    if (conn_cb != NULL) conn_cb(i, true);
}

static void on_disconnected(struct bt_conn *conn, uint8_t reason) {
    uint8_t i = bt_conn_index(conn);
    struct bt_conn *old = NULL;
    K_SPINLOCK(&conns_lock) {
        old = conns[i];
        conns[i] = NULL;
    }
    if (old != NULL) bt_conn_unref(old);
    APP_LOGI("disconnected (reason 0x%02x)", reason);
    if (conn_cb != NULL) conn_cb(i, false);
}

static void on_recycled(void) {
    k_work_submit(&adv_work);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
    .connected = on_connected,
    .disconnected = on_disconnected,
    .recycled = on_recycled,
};

// New reference to the connection, or NULL; release with bt_conn_unref().
static struct bt_conn *conn_get(hal_ble_conn_t id) {
    struct bt_conn *conn = NULL;
    if (id >= ARRAY_SIZE(conns)) return NULL;
    K_SPINLOCK(&conns_lock) {
        if (conns[id] != NULL) conn = bt_conn_ref(conns[id]);
    }
    return conn;
}

int hal_ble_init(const char *device_name, hal_ble_rx_cb_t on_rx, hal_ble_conn_cb_t on_conn) {
    if (device_name == NULL || on_rx == NULL || on_conn == NULL) return HAL_ERR_INVALID;
    rx_cb = on_rx;
    conn_cb = on_conn;

    int err = bt_enable(NULL);
    if (err != 0) {
        APP_LOGE("bt_enable failed (%d)", err);
        return HAL_ERR_IO;
    }
    if (bt_set_name(device_name) != 0) return HAL_ERR_INVALID;
    k_work_submit(&adv_work);
    return HAL_OK;
}

// One indication in flight (one caller at a time).
static struct bt_gatt_indicate_params ind_params;
static K_SEM_DEFINE(ind_done, 0, 1);
static int ind_result;

static void on_indicate_result(struct bt_conn *conn, struct bt_gatt_indicate_params *params, uint8_t err) {
    ARG_UNUSED(conn);
    ARG_UNUSED(params);
    ind_result = err == 0 ? HAL_OK : HAL_ERR_IO;
}

static void on_indicate_destroy(struct bt_gatt_indicate_params *params) {
    ARG_UNUSED(params);
    k_sem_give(&ind_done);  // params may be reused now
}

static int map_err(int err) {
    return err == 0 ? HAL_OK : err == -ENOTCONN ? HAL_ERR_NODEV : HAL_ERR_IO;
}

static int indicate(struct bt_conn *conn, const uint8_t *data, size_t len) {
    ind_params = (struct bt_gatt_indicate_params){
        .attr = CHR_VALUE_ATTR,
        .func = on_indicate_result,
        .destroy = on_indicate_destroy,
        .data = data,
        .len = (uint16_t)len,
    };
    ind_result = HAL_ERR_IO;  // unless the peer confirms
    k_sem_reset(&ind_done);
    int err = bt_gatt_indicate(conn, &ind_params);
    if (err != 0) return map_err(err);
    // Ends with the confirmation, the 30 s ATT timeout or the disconnection.
    k_sem_take(&ind_done, K_FOREVER);
    return ind_result;
}

bool hal_ble_subscribed(hal_ble_conn_t id) {
    struct bt_conn *conn = conn_get(id);
    if (conn == NULL) return false;
    bool subscribed = bt_gatt_is_subscribed(conn, CHR_VALUE_ATTR, BT_GATT_CCC_NOTIFY) ||
                      bt_gatt_is_subscribed(conn, CHR_VALUE_ATTR, BT_GATT_CCC_INDICATE);
    bt_conn_unref(conn);
    return subscribed;
}

int hal_ble_send(hal_ble_conn_t id, const uint8_t *data, size_t len) {
    struct bt_conn *conn = conn_get(id);
    if (conn == NULL) return HAL_ERR_NODEV;

    int result;
    if (len == 0 || len > hal_ble_max_payload(id)) {
        result = HAL_ERR_INVALID;
    } else if (bt_gatt_is_subscribed(conn, CHR_VALUE_ATTR, BT_GATT_CCC_INDICATE)) {
        result = indicate(conn, data, len);
    } else if (bt_gatt_is_subscribed(conn, CHR_VALUE_ATTR, BT_GATT_CCC_NOTIFY)) {
        // Outside the system work queue the ATT buffer allocation waits for a free
        // buffer, so a long transfer is paced by the link.
        result = map_err(bt_gatt_notify(conn, CHR_VALUE_ATTR, data, (uint16_t)len));
    } else {
        result = HAL_ERR_INVALID;
    }
    bt_conn_unref(conn);
    return result;
}

size_t hal_ble_max_payload(hal_ble_conn_t id) {
    struct bt_conn *conn = conn_get(id);
    if (conn == NULL) return 0;
    uint16_t mtu = bt_gatt_get_mtu(conn);
    bt_conn_unref(conn);
    return mtu > 3 ? mtu - 3u : 0;
}

// Broadcast set: legacy PDUs, scannable (name in the scan response), not connectable,
// identity address (fixed: SpinRX binds to it). Created on first use.
#define BCAST_ITVL_MIN_MS 200
#define BCAST_ITVL_MAX_MS 250
#define BCAST_MAX_FIELDS  8

static struct bt_le_ext_adv *bcast_adv;
static bool bcast_started;
static K_MUTEX_DEFINE(bcast_lock);

int hal_ble_broadcast_set(const uint8_t *ad, size_t len) {
    if (ad == NULL || len == 0 || len > HAL_BLE_BROADCAST_MAX) return HAL_ERR_INVALID;

    // Zephyr takes the AD structures one by one.
    struct bt_data fields[BCAST_MAX_FIELDS];
    size_t count = 0;
    for (size_t i = 0; i < len; i += 1 + ad[i]) {
        if (ad[i] == 0 || i + 1 + ad[i] > len || count == ARRAY_SIZE(fields)) return HAL_ERR_INVALID;
        fields[count++] = (struct bt_data){
            .type = ad[i + 1],
            .data_len = (uint8_t)(ad[i] - 1),
            .data = &ad[i + 2],
        };
    }

    int err = 0;
    k_mutex_lock(&bcast_lock, K_FOREVER);
    if (bcast_adv == NULL) {
        struct bt_le_adv_param param = BT_LE_ADV_PARAM_INIT(
            BT_LE_ADV_OPT_SCANNABLE | BT_LE_ADV_OPT_USE_IDENTITY,
            BT_GAP_MS_TO_ADV_INTERVAL(BCAST_ITVL_MIN_MS), BT_GAP_MS_TO_ADV_INTERVAL(BCAST_ITVL_MAX_MS),
            NULL);
        param.sid = 1;
        err = bt_le_ext_adv_create(&param, NULL, &bcast_adv);
        if (err != 0) APP_LOGE("broadcast set create failed (%d)", err);
    }
    if (err == 0) {
        const char *name = bt_get_name();
        const struct bt_data sd[] = {
            BT_DATA(BT_DATA_NAME_COMPLETE, name, strlen(name)),
        };
        err = bt_le_ext_adv_set_data(bcast_adv, fields, count, sd, ARRAY_SIZE(sd));
        if (err != 0) APP_LOGE("broadcast data failed (%d)", err);
    }
    if (err == 0 && !bcast_started) {
        err = bt_le_ext_adv_start(bcast_adv, BT_LE_EXT_ADV_START_DEFAULT);
        if (err != 0) APP_LOGE("broadcast start failed (%d)", err);
        bcast_started = err == 0;
    }
    k_mutex_unlock(&bcast_lock);
    return err == 0 ? HAL_OK : HAL_ERR_IO;
}
