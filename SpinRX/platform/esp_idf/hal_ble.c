#include "hal_ble.h"

#include <string.h>

#include "esp_random.h"
#include "hal_log.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

APP_LOG_MODULE(ble);

void ble_store_config_init(void);  // NimBLE's bond storage (NVS); no header declares it

#define SCAN_ITVL    160  // 100 ms, in 0.625 ms units
#define SCAN_WINDOW  80   // listen half the time: the radio also serves the phone
#define ADV_INSTANCE 0
#define ADV_ITVL     510  // 318.75 ms, one of the intervals Apple recommends
#define NAME_MAX_LEN 11   // what fits in the scan response next to the ANCS UUID
#define PASSKEY_MOD  1000000

// All UUIDs little-endian, as NimBLE wants them.
// SpinRX's own service: the phone app finds SpinRX by it.
// 25AE1451-05D3-4C5B-8281-93D4E07420CF
static const ble_uuid128_t spinrx_svc_uuid =
    BLE_UUID128_INIT(0xcf, 0x20, 0x74, 0xe0, 0xd4, 0x93, 0x81, 0x82,
                     0x5b, 0x4c, 0xd3, 0x05, 0x51, 0x14, 0xae, 0x25);
// Its one characteristic, readable only on an encrypted link: the app reads it to know
// pairing worked. 25AE1452-05D3-4C5B-8281-93D4E07420CF
static const ble_uuid128_t spinrx_paired_uuid =
    BLE_UUID128_INIT(0xcf, 0x20, 0x74, 0xe0, 0xd4, 0x93, 0x81, 0x82,
                     0x5b, 0x4c, 0xd3, 0x05, 0x52, 0x14, 0xae, 0x25);
// Firmware version, text. 25AE1453-05D3-4C5B-8281-93D4E07420CF
static const ble_uuid128_t spinrx_version_uuid =
    BLE_UUID128_INIT(0xcf, 0x20, 0x74, 0xe0, 0xd4, 0x93, 0x81, 0x82,
                     0x5b, 0x4c, 0xd3, 0x05, 0x53, 0x14, 0xae, 0x25);
// ANCS events for the app's log. 25AE1454-05D3-4C5B-8281-93D4E07420CF
static const ble_uuid128_t spinrx_event_uuid =
    BLE_UUID128_INIT(0xcf, 0x20, 0x74, 0xe0, 0xd4, 0x93, 0x81, 0x82,
                     0x5b, 0x4c, 0xd3, 0x05, 0x54, 0x14, 0xae, 0x25);
// Apple Notification Center Service, from Apple's specification.
// 7905F431-B5CE-4E99-A40F-4B1E122D00D0
static const ble_uuid128_t ancs_svc_uuid =
    BLE_UUID128_INIT(0xd0, 0x00, 0x2d, 0x12, 0x1e, 0x4b, 0x0f, 0xa4,
                     0x99, 0x4e, 0xce, 0xb5, 0x31, 0xf4, 0x05, 0x79);
// Notification Source 9FBF120D-6301-42D9-8C58-25E699A21DBD
static const ble_uuid128_t ancs_source_uuid =
    BLE_UUID128_INIT(0xbd, 0x1d, 0xa2, 0x99, 0xe6, 0x25, 0x58, 0x8c,
                     0xd9, 0x42, 0x01, 0x63, 0x0d, 0x12, 0xbf, 0x9f);
// Control Point 69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9
static const ble_uuid128_t ancs_control_uuid =
    BLE_UUID128_INIT(0xd9, 0xd9, 0xaa, 0xfd, 0xbd, 0x9b, 0x21, 0x98,
                     0xa8, 0x49, 0xe1, 0x45, 0xf3, 0xd8, 0xd1, 0x69);
// Data Source 22EAC6E9-24D6-4BB5-BE44-B36ACE7C7BFB
static const ble_uuid128_t ancs_data_uuid =
    BLE_UUID128_INIT(0xfb, 0x7b, 0x7c, 0xce, 0x6a, 0xb3, 0x44, 0xbe,
                     0xb5, 0x4b, 0xd6, 0x24, 0xe9, 0xc6, 0xea, 0x22);

static int on_paired_read(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt,
                          void *arg) {
    (void)conn;
    (void)attr;
    (void)arg;
    static const uint8_t version = 1;
    return os_mbuf_append(ctxt->om, &version, sizeof(version)) == 0 ? 0
                                                                     : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static const char *s_version;

static int on_version_read(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt,
                           void *arg) {
    (void)conn;
    (void)attr;
    (void)arg;
    return os_mbuf_append(ctxt->om, s_version, (uint16_t)strlen(s_version)) == 0
               ? 0
               : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static uint16_t s_event_handle;
static volatile bool s_event_subscribed;

// Notify only, but NimBLE wants an access callback
static int on_event_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt,
                           void *arg) {
    (void)conn;
    (void)attr;
    (void)ctxt;
    (void)arg;
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_chr_def s_spinrx_chrs[] = {
    {
        .uuid = &spinrx_paired_uuid.u,
        .access_cb = on_paired_read,
        .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN,
    },
    {
        .uuid = &spinrx_version_uuid.u,
        .access_cb = on_version_read,
        .flags = BLE_GATT_CHR_F_READ,
    },
    {
        .uuid = &spinrx_event_uuid.u,
        .access_cb = on_event_access,
        .flags = BLE_GATT_CHR_F_NOTIFY,
        .val_handle = &s_event_handle,
    },
    {0},
};

static const struct ble_gatt_svc_def s_services[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &spinrx_svc_uuid.u, .characteristics = s_spinrx_chrs},
    {0},
};

typedef struct {
    uint16_t val;   // value handle
    uint16_t end;   // last handle of the characteristic
    uint16_t cccd;  // its Client Characteristic Configuration descriptor
} remote_chr_t;

// The phone link. Written in the BLE host task only.
static const hal_ble_callbacks_t *s_cb;
static const char *s_name;
static uint8_t s_own_addr_type;
static volatile uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
static struct {
    uint16_t svc_start, svc_end;
    uint16_t defs[8];  // declaration handles of the service's characteristics
    uint8_t ndefs;
    remote_chr_t source, control, data;
    volatile bool ready;
} s_ancs;

static int on_gap_event(struct ble_gap_event *event, void *arg);

// --- Scanning ---------------------------------------------------------------

static void start_scan(void) {
    const struct ble_gap_ext_disc_params params = {
        .itvl = SCAN_ITVL,
        .window = SCAN_WINDOW,
        .passive = 1,  // just listen, never ask for scan responses
    };
    // duration 0 = until stopped; no duplicate filter, every update matters
    int rc = ble_gap_ext_disc(s_own_addr_type, 0, 0, 0, BLE_HCI_SCAN_FILT_NO_WL, 0,
                              &params, NULL, on_gap_event, NULL);
    if (rc != 0) {
        APP_LOGE("scan start: %d", rc);
    }
}

// --- Advertising ------------------------------------------------------------

static int set_adv_data(const uint8_t *data, size_t len, bool scan_rsp) {
    struct os_mbuf *om = ble_hs_mbuf_from_flat(data, (uint16_t)len);
    if (om == NULL) return BLE_HS_ENOMEM;
    return scan_rsp ? ble_gap_ext_adv_rsp_set_data(ADV_INSTANCE, om)
                    : ble_gap_ext_adv_set_data(ADV_INSTANCE, om);
}

static int configure_advertising(void) {
    // Legacy PDUs so every phone sees it; connectable for the phone
    const struct ble_gap_ext_adv_params params = {
        .legacy_pdu = 1,
        .connectable = 1,
        .scannable = 1,
        .own_addr_type = s_own_addr_type,
        .itvl_min = ADV_ITVL,
        .itvl_max = ADV_ITVL,
        .primary_phy = BLE_HCI_LE_PHY_1M,
        .secondary_phy = BLE_HCI_LE_PHY_1M,
        .tx_power = 127,  // controller's choice
        .sid = ADV_INSTANCE,
    };
    int rc = ble_gap_ext_adv_configure(ADV_INSTANCE, &params, NULL, on_gap_event, NULL);
    if (rc != 0) return rc;

    // Advertisement: flags + SpinRX service UUID
    uint8_t adv[3 + 2 + 16];
    adv[0] = 2;
    adv[1] = BLE_HS_ADV_TYPE_FLAGS;
    adv[2] = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    adv[3] = 17;
    adv[4] = BLE_HS_ADV_TYPE_COMP_UUIDS128;
    memcpy(&adv[5], spinrx_svc_uuid.value, 16);
    rc = set_adv_data(adv, sizeof(adv), false);
    if (rc != 0) return rc;

    // Scan response: name + ANCS solicitation, which tells iOS SpinRX wants ANCS
    size_t name_len = strlen(s_name);
    uint8_t rsp[2 + NAME_MAX_LEN + 2 + 16];
    size_t n = 0;
    rsp[n++] = (uint8_t)(1 + name_len);
    rsp[n++] = BLE_HS_ADV_TYPE_COMP_NAME;
    memcpy(&rsp[n], s_name, name_len);
    n += name_len;
    rsp[n++] = 17;
    rsp[n++] = BLE_HS_ADV_TYPE_SOL_UUIDS128;
    memcpy(&rsp[n], ancs_svc_uuid.value, 16);
    n += 16;
    return set_adv_data(rsp, n, true);
}

static void advertise(void) {
    int rc = ble_gap_ext_adv_start(ADV_INSTANCE, 0, 0);  // until a phone connects
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        APP_LOGE("advertising start: %d", rc);
    }
}

// --- ANCS client ------------------------------------------------------------
// After encryption: find the service, its three characteristics and the descriptors
// of the two that notify, then subscribe to Data Source and then Notification Source
// (in that order, so no answer is missed once notifications start).

static int ancs_failed(const char *step, int status) {
    APP_LOGW("no ANCS (%s: %d)", step, status);
    s_cb->on_phone(HAL_BLE_PHONE_NO_ANCS, 0);
    return 0;
}

static int on_subscribed(uint16_t conn, const struct ble_gatt_error *error,
                         struct ble_gatt_attr *attr, void *arg);

static void subscribe(uint16_t conn, remote_chr_t *chr) {
    static const uint8_t notify_on[2] = {0x01, 0x00};
    int rc = ble_gattc_write_flat(conn, chr->cccd, notify_on, sizeof(notify_on),
                                  on_subscribed, chr);
    if (rc != 0) ancs_failed("subscribe", rc);
}

static int on_subscribed(uint16_t conn, const struct ble_gatt_error *error,
                         struct ble_gatt_attr *attr, void *arg) {
    (void)attr;
    if (error->status != 0) return ancs_failed("subscribe", error->status);
    if (arg == &s_ancs.data) {
        subscribe(conn, &s_ancs.source);
    } else {
        s_ancs.ready = true;
        APP_LOGI("ANCS ready");
        s_cb->on_phone(HAL_BLE_PHONE_ANCS_READY, 0);
    }
    return 0;
}

static int on_dsc(uint16_t conn, const struct ble_gatt_error *error, uint16_t chr_val_handle,
                  const struct ble_gatt_dsc *dsc, void *arg);

static void find_cccd(uint16_t conn, remote_chr_t *chr) {
    int rc = ble_gattc_disc_all_dscs(conn, chr->val, chr->end, on_dsc, chr);
    if (rc != 0) ancs_failed("descriptors", rc);
}

static int on_dsc(uint16_t conn, const struct ble_gatt_error *error, uint16_t chr_val_handle,
                  const struct ble_gatt_dsc *dsc, void *arg) {
    (void)chr_val_handle;
    remote_chr_t *chr = arg;
    if (error->status == 0) {
        if (ble_uuid_cmp(&dsc->uuid.u, BLE_UUID16_DECLARE(BLE_GATT_DSC_CLT_CFG_UUID16)) == 0) {
            chr->cccd = dsc->handle;
        }
        return 0;
    }
    if (error->status != BLE_HS_EDONE) return ancs_failed("descriptors", error->status);
    if (chr->cccd == 0) return ancs_failed("descriptors", 0);
    if (chr == &s_ancs.data) {
        find_cccd(conn, &s_ancs.source);
    } else {
        subscribe(conn, &s_ancs.data);
    }
    return 0;
}

// A characteristic ends where the next one starts, or with the service.
static void set_end(remote_chr_t *chr) {
    chr->end = s_ancs.svc_end;
    for (uint8_t i = 0; i < s_ancs.ndefs; i++) {
        if (s_ancs.defs[i] > chr->val && s_ancs.defs[i] - 1 < chr->end) {
            chr->end = (uint16_t)(s_ancs.defs[i] - 1);
        }
    }
}

static int on_chr(uint16_t conn, const struct ble_gatt_error *error,
                  const struct ble_gatt_chr *chr, void *arg) {
    (void)arg;
    if (error->status == 0) {
        if (s_ancs.ndefs < sizeof(s_ancs.defs) / sizeof(s_ancs.defs[0])) {
            s_ancs.defs[s_ancs.ndefs++] = chr->def_handle;
        }
        if (ble_uuid_cmp(&chr->uuid.u, &ancs_source_uuid.u) == 0) {
            s_ancs.source.val = chr->val_handle;
        } else if (ble_uuid_cmp(&chr->uuid.u, &ancs_control_uuid.u) == 0) {
            s_ancs.control.val = chr->val_handle;
        } else if (ble_uuid_cmp(&chr->uuid.u, &ancs_data_uuid.u) == 0) {
            s_ancs.data.val = chr->val_handle;
        }
        return 0;
    }
    if (error->status != BLE_HS_EDONE) return ancs_failed("characteristics", error->status);
    if (s_ancs.source.val == 0 || s_ancs.control.val == 0 || s_ancs.data.val == 0) {
        return ancs_failed("characteristics", 0);
    }
    set_end(&s_ancs.source);
    set_end(&s_ancs.data);
    find_cccd(conn, &s_ancs.data);
    return 0;
}

static int on_svc(uint16_t conn, const struct ble_gatt_error *error,
                  const struct ble_gatt_svc *svc, void *arg) {
    (void)arg;
    if (error->status == 0) {
        s_ancs.svc_start = svc->start_handle;
        s_ancs.svc_end = svc->end_handle;
        return 0;
    }
    if (error->status != BLE_HS_EDONE || s_ancs.svc_end == 0) {
        return ancs_failed("service", error->status);
    }
    int rc = ble_gattc_disc_all_chrs(conn, s_ancs.svc_start, s_ancs.svc_end, on_chr, NULL);
    if (rc != 0) ancs_failed("characteristics", rc);
    return 0;
}

static void start_ancs(uint16_t conn) {
    int rc = ble_gattc_disc_svc_by_uuid(conn, &ancs_svc_uuid.u, on_svc, NULL);
    if (rc != 0) ancs_failed("service", rc);
}

static int on_command_written(uint16_t conn, const struct ble_gatt_error *error,
                              struct ble_gatt_attr *attr, void *arg) {
    (void)conn;
    (void)attr;
    (void)arg;
    if (error->status != 0) {
        APP_LOGW("ANCS command: 0x%x", error->status);  // e.g. unknown notification
    }
    return 0;
}

int hal_ble_ancs_command(const uint8_t *data, size_t len) {
    if (data == NULL || len == 0 || len > BLE_ATT_ATTR_MAX_LEN) return HAL_ERR_INVALID;
    uint16_t conn = s_conn;
    if (conn == BLE_HS_CONN_HANDLE_NONE || !s_ancs.ready) return HAL_ERR_NODEV;
    int rc = ble_gattc_write_flat(conn, s_ancs.control.val, data, (uint16_t)len,
                                  on_command_written, NULL);
    if (rc == BLE_HS_ENOTCONN) return HAL_ERR_NODEV;
    return rc == 0 ? HAL_OK : HAL_ERR_IO;
}

int hal_ble_phone_log(const char *text, size_t len) {
    if (text == NULL || len == 0 || len > BLE_ATT_ATTR_MAX_LEN) return HAL_ERR_INVALID;
    uint16_t conn = s_conn;
    // Only on the link ANCS came from, which is encrypted
    if (conn == BLE_HS_CONN_HANDLE_NONE || !s_ancs.ready || !s_event_subscribed) {
        return HAL_ERR_NODEV;
    }
    struct os_mbuf *om = ble_hs_mbuf_from_flat(text, (uint16_t)len);
    if (om == NULL) return HAL_ERR_NO_SPACE;
    int rc = ble_gatts_notify_custom(conn, s_event_handle, om);  // consumes om
    return rc == 0 ? HAL_OK : HAL_ERR_IO;
}

// --- GAP events -------------------------------------------------------------

static void on_notify(const struct ble_gap_event *event) {
    static uint8_t buf[BLE_ATT_ATTR_MAX_LEN];  // host task only
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(event->notify_rx.om, buf, sizeof(buf), &len) != 0) return;
    uint16_t handle = event->notify_rx.attr_handle;
    if (handle == s_ancs.source.val) {
        s_cb->on_ancs_source(buf, len);
    } else if (handle == s_ancs.data.val) {
        s_cb->on_ancs_data(buf, len);
    }
}

static int on_gap_event(struct ble_gap_event *event, void *arg) {
    (void)arg;
    int rc;
    switch (event->type) {
    case BLE_GAP_EVENT_EXT_DISC: {
        const struct ble_gap_ext_disc_desc *d = &event->ext_disc;
        if (d->data_status != BLE_GAP_EXT_ADV_DATA_STATUS_COMPLETE) break;
        hal_ble_addr_t addr = {.type = d->addr.type};
        memcpy(addr.val, d->addr.val, sizeof(addr.val));
        s_cb->on_adv(&addr, d->rssi, d->data, d->length_data);
        break;
    }
    case BLE_GAP_EVENT_DISC_COMPLETE:
        APP_LOGW("scan stopped (%d), restarting", event->disc_complete.reason);
        start_scan();
        break;

    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            advertise();
            break;
        }
        s_conn = event->connect.conn_handle;
        memset(&s_ancs, 0, sizeof(s_ancs));
        APP_LOGI("phone connected");
        s_cb->on_phone(HAL_BLE_PHONE_CONNECTED, 0);
        // Encrypt right away: a bonded phone just resumes, a new one pairs.
        // ANCS only works on an encrypted link.
        rc = ble_gap_security_initiate(s_conn);
        if (rc != 0) {
            APP_LOGW("security: %d", rc);
            ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        APP_LOGI("phone disconnected (0x%x)", event->disconnect.reason);
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        s_ancs.ready = false;
        s_event_subscribed = false;
        s_cb->on_phone(HAL_BLE_PHONE_DISCONNECTED, 0);
        advertise();
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        // reason 0: a phone connected, advertising resumes when it leaves
        if (event->adv_complete.reason != 0) advertise();
        break;

    case BLE_GAP_EVENT_PASSKEY_ACTION:
        if (event->passkey.params.action == BLE_SM_IOACT_DISP) {
            struct ble_sm_io io = {
                .action = BLE_SM_IOACT_DISP,
                .passkey = esp_random() % PASSKEY_MOD,
            };
            rc = ble_sm_inject_io(event->passkey.conn_handle, &io);
            if (rc == 0) {
                s_cb->on_phone(HAL_BLE_PHONE_PASSKEY, io.passkey);
            } else {
                APP_LOGW("passkey: %d", rc);
            }
        }
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        if (event->enc_change.status != 0) {
            APP_LOGW("pairing failed: %d", event->enc_change.status);
            ble_gap_terminate(event->enc_change.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
            break;
        }
        APP_LOGI("link encrypted");
        s_cb->on_phone(HAL_BLE_PHONE_SECURED, 0);
        start_ancs(event->enc_change.conn_handle);
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        // The phone forgot SpinRX and pairs again: drop the old bond, then accept
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_NOTIFY_RX:
        on_notify(event);
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == s_event_handle) {
            s_event_subscribed = event->subscribe.cur_notify;
        }
        break;
    default:
        break;
    }
    return 0;
}

// --- Stack ------------------------------------------------------------------

static void on_sync(void) {
    int rc = ble_hs_util_ensure_addr(0);
    if (rc == 0) rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        APP_LOGE("no BLE address: %d", rc);
        return;
    }
    rc = configure_advertising();
    if (rc == 0) {
        advertise();
    } else {
        APP_LOGE("advertising setup: %d", rc);
    }
    start_scan();
    APP_LOGI("BLE ready: scanning, advertising as %s", s_name);
}

static void on_reset(int reason) {
    APP_LOGW("BLE reset: %d", reason);  // on_sync runs again when it recovers
}

static void host_task(void *param) {
    (void)param;
    nimble_port_run();  // returns only after nimble_port_stop()
    nimble_port_freertos_deinit();
}

int hal_ble_start(const char *name, const char *firmware_version, const hal_ble_callbacks_t *cb) {
    if (name == NULL || strlen(name) == 0 || strlen(name) > NAME_MAX_LEN ||
        firmware_version == NULL || cb == NULL ||
        cb->on_adv == NULL || cb->on_phone == NULL || cb->on_ancs_source == NULL ||
        cb->on_ancs_data == NULL) {
        return HAL_ERR_INVALID;
    }
    s_cb = cb;
    s_name = name;
    s_version = firmware_version;
    if (nimble_port_init() != ESP_OK) return HAL_ERR_IO;

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    // Passkey pairing (SpinRX shows it, the phone types it), LE Secure Connections,
    // bonded so it happens once
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_DISP_ONLY;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_gatts_count_cfg(s_services) != 0 || ble_gatts_add_svcs(s_services) != 0) {
        return HAL_ERR_IO;
    }
    if (ble_svc_gap_device_name_set(name) != 0) return HAL_ERR_INVALID;
    ble_store_config_init();

    nimble_port_freertos_init(host_task);
    return HAL_OK;
}
