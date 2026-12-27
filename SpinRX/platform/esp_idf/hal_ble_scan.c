#include "hal_ble_scan.h"

#include <string.h>

#include "hal_log.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

APP_LOG_MODULE(ble_scan);

#define SCAN_ITVL   160  // 100 ms, in 0.625 ms units
#define SCAN_WINDOW 160  // = interval: listen all the time

static hal_ble_adv_cb_t s_cb;

static int on_gap_event(struct ble_gap_event *event, void *arg);

static void start_scan(void) {
    const struct ble_gap_ext_disc_params params = {
        .itvl = SCAN_ITVL,
        .window = SCAN_WINDOW,
        .passive = 1,  // just listen, never ask for scan responses
    };
    // duration 0 = until stopped; no duplicate filter, every update matters
    int rc = ble_gap_ext_disc(BLE_OWN_ADDR_PUBLIC, 0, 0, 0, BLE_HCI_SCAN_FILT_NO_WL, 0,
                              &params, NULL, on_gap_event, NULL);
    if (rc != 0) {
        APP_LOGE("scan start: %d", rc);
    }
}

static int on_gap_event(struct ble_gap_event *event, void *arg) {
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_EXT_DISC: {
        const struct ble_gap_ext_disc_desc *d = &event->ext_disc;
        if (d->data_status != BLE_GAP_EXT_ADV_DATA_STATUS_COMPLETE) break;
        hal_ble_addr_t addr = {.type = d->addr.type};
        memcpy(addr.val, d->addr.val, sizeof(addr.val));
        s_cb(&addr, d->rssi, d->data, d->length_data);
        break;
    }
    case BLE_GAP_EVENT_DISC_COMPLETE:
        APP_LOGW("scan stopped (%d), restarting", event->disc_complete.reason);
        start_scan();
        break;
    default:
        break;
    }
    return 0;
}

static void on_sync(void) {
    APP_LOGI("BLE ready, scanning");
    start_scan();
}

static void on_reset(int reason) {
    APP_LOGW("BLE reset: %d", reason);  // on_sync runs again when it recovers
}

static void host_task(void *param) {
    (void)param;
    nimble_port_run();  // returns only after nimble_port_stop()
    nimble_port_freertos_deinit();
}

int hal_ble_scan_start(hal_ble_adv_cb_t cb) {
    if (cb == NULL) return HAL_ERR_INVALID;
    s_cb = cb;
    if (nimble_port_init() != ESP_OK) return HAL_ERR_IO;
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    nimble_port_freertos_init(host_task);
    return HAL_OK;
}
