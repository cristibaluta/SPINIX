#include "task_receiver.h"

#include <string.h>

#include "hal_kv.h"
#include "hal_log.h"
#include "hal_os.h"

APP_LOG_MODULE(receiver);

#define BIND_MIN_RSSI   (-65)      // dBm: only a SpinTX right next to SpinRX gets bound
#define LOST_AFTER_US   5000000LL  // SpinTX broadcasts every second
#define KV_KEY_TX       "tx_addr"
#define ADDR_TYPE_NONE  0xFF       // saved as the address type when not bound

typedef struct {
    hal_ble_addr_t addr;
    int8_t rssi;
    spinix_broadcast_t values;
} packet_t;

HAL_QUEUE_DEFINE(s_packets, sizeof(packet_t), 8);

// Shared with the display and button tasks, under s_lock
static hal_mutex_t s_lock;
static bool s_bound;
static hal_ble_addr_t s_tx;
static bool s_has_values;
static spinix_broadcast_t s_values;
static int8_t s_rssi;
static int64_t s_values_at_us;
static bool s_has_time;
static uint32_t s_time_unix_s;
static int64_t s_time_at_us;

static void save_binding(const hal_ble_addr_t *addr) {
    int err = hal_kv_save(KV_KEY_TX, addr, sizeof(*addr));
    if (err != HAL_OK) {
        APP_LOGE("binding not saved: %s", hal_err_str(err));
    }
}

void receiver_init(void) {
    hal_mutex_init(&s_lock);
    hal_queue_init(&s_packets);
    hal_kv_init();

    hal_ble_addr_t addr;
    if (hal_kv_load(KV_KEY_TX, &addr, sizeof(addr)) == (int)sizeof(addr) &&
        addr.type != ADDR_TYPE_NONE) {
        s_tx = addr;
        s_bound = true;
        APP_LOGI("bound to %02X:%02X:%02X:%02X:%02X:%02X", addr.val[5], addr.val[4],
                 addr.val[3], addr.val[2], addr.val[1], addr.val[0]);
    } else {
        APP_LOGI("not bound, searching");
    }
}

// BLE stack context: keep it short
void receiver_on_adv(const hal_ble_addr_t *addr, int8_t rssi, const uint8_t *ad, size_t len) {
    packet_t p = {.addr = *addr, .rssi = rssi};
    if (spinix_broadcast_decode(ad, len, &p.values)) {
        hal_queue_send(&s_packets, &p, 0);  // dropped if full: the next one comes in 1 s
    }
}

static bool same_addr(const hal_ble_addr_t *a, const hal_ble_addr_t *b) {
    return a->type == b->type && memcmp(a->val, b->val, sizeof(a->val)) == 0;
}

static void handle(const packet_t *p) {
    bool newly_bound = false;
    hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
    if (!s_bound && p->rssi >= BIND_MIN_RSSI) {
        s_tx = p->addr;
        s_bound = true;
        newly_bound = true;
    }
    if (s_bound && same_addr(&p->addr, &s_tx)) {
        int64_t now = hal_now_us();
        spinix_broadcast_merge(&s_values, &p->values);
        s_rssi = p->rssi;
        // Only ride packets say the values are fresh: they are the ones on air every second
        if (p->values.type == SPINIX_BC_RIDE) {
            s_has_values = true;
            s_values_at_us = now;
            if (p->values.flags & SPINIX_BC_F_TIME) {
                s_has_time = true;
                s_time_unix_s = p->values.time_unix_s;
                s_time_at_us = now;
            }
        }
    }
    hal_mutex_unlock(&s_lock);

    if (newly_bound) {
        APP_LOGI("bound to SpinTX %02X:%02X:%02X:%02X:%02X:%02X (%d dBm)", p->addr.val[5],
                 p->addr.val[4], p->addr.val[3], p->addr.val[2], p->addr.val[1],
                 p->addr.val[0], p->rssi);
        save_binding(&p->addr);
    }
}

void task_receiver(void *params) {
    (void)params;
    packet_t p;
    while (1) {
        if (hal_queue_receive(&s_packets, &p, HAL_WAIT_FOREVER) == HAL_OK) {
            handle(&p);
        }
    }
}

rx_state_t receiver_state(void) {
    rx_state_t st = {0};
    int64_t now = hal_now_us();
    hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
    if (!s_bound) {
        st.link = LINK_SEARCHING;
    } else if (s_has_values && now - s_values_at_us < LOST_AFTER_US) {
        st.link = LINK_LIVE;
    } else {
        st.link = LINK_LOST;
    }
    st.has_values = s_has_values;
    st.values = s_values;
    st.rssi = s_rssi;
    st.time_valid = s_has_time;
    st.time_unix_s = (int64_t)s_time_unix_s + (now - s_time_at_us) / 1000000;
    hal_mutex_unlock(&s_lock);
    return st;
}

void receiver_unbind(void) {
    hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
    s_bound = false;
    s_has_values = false;
    s_values = (spinix_broadcast_t){0};
    hal_mutex_unlock(&s_lock);

    APP_LOGI("unbound, searching");
    hal_ble_addr_t none = {.type = ADDR_TYPE_NONE};
    save_binding(&none);
}
