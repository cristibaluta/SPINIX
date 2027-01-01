#include "task_phone.h"

#include <stdio.h>
#include <string.h>

#include "hal_log.h"
#include "hal_os.h"
#include "text.h"

APP_LOG_MODULE(phone);

#define SHOW_FOR_US    20000000LL  // a notification stays this long; a call until it ends
#define DATA_STALE_US  1000000LL   // pieces of one answer come back to back
#define PENDING_MAX    8           // notifications asked about, waiting for their text

typedef enum { MSG_LINK, MSG_SOURCE, MSG_DATA } msg_kind_t;

typedef struct {
    uint8_t kind;   // msg_kind_t
    uint8_t event;  // MSG_LINK: hal_ble_phone_event_t
    uint16_t len;   // MSG_DATA
    uint32_t passkey;
    ancs_source_t source;
    uint8_t data[ANCS_ANSWER_MAX];
} msg_t;

HAL_QUEUE_DEFINE(s_msgs, sizeof(msg_t), 12);

// Shared with the display and button tasks, under s_lock
static hal_mutex_t s_lock;
static phone_state_t s_state;
static uint32_t s_shown_uid;
static int64_t s_shown_at_us;

// task_phone only
static ancs_reader_t s_reader;
static int64_t s_data_at_us;
static struct {
    uint32_t uid;
    uint8_t category;
} s_pending[PENDING_MAX];
static unsigned s_pending_next;

void phone_init(void) {
    hal_mutex_init(&s_lock);
    hal_queue_init(&s_msgs);
}

// --- BLE stack context: copy and return -------------------------------------

static void post(const msg_t *m) {
    if (hal_queue_send(&s_msgs, m, 0) != HAL_OK) {
        APP_LOGW("queue full, phone message dropped");
    }
}

void phone_on_link(hal_ble_phone_event_t event, uint32_t passkey) {
    msg_t m = {.kind = MSG_LINK, .event = (uint8_t)event, .passkey = passkey};
    post(&m);
}

void phone_on_ancs_source(const uint8_t *data, size_t len) {
    msg_t m = {.kind = MSG_SOURCE};
    if (!ancs_parse_source(data, len, &m.source)) return;
    // On subscribing, iOS replays everything already in its notification center
    if (m.source.flags & ANCS_FLAG_PRE_EXISTING) return;
    if (m.source.event == ANCS_EVENT_MODIFIED) return;
    post(&m);
}

void phone_on_ancs_data(const uint8_t *data, size_t len) {
    if (len == 0 || len > ANCS_ANSWER_MAX) return;
    msg_t m = {.kind = MSG_DATA, .len = (uint16_t)len};
    memcpy(m.data, data, len);
    post(&m);
}

// --- Task -------------------------------------------------------------------

static void handle_link(const msg_t *m) {
    phone_link_t link;
    switch ((hal_ble_phone_event_t)m->event) {
    case HAL_BLE_PHONE_DISCONNECTED: link = PHONE_NONE; break;
    case HAL_BLE_PHONE_CONNECTED:
    case HAL_BLE_PHONE_SECURED: link = PHONE_CONNECTING; break;
    case HAL_BLE_PHONE_PASSKEY: link = PHONE_PAIRING; break;
    case HAL_BLE_PHONE_ANCS_READY: link = PHONE_READY; break;
    default: link = PHONE_NO_ANCS; break;
    }
    hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
    s_state.link = link;
    s_state.passkey = m->passkey;
    if (link == PHONE_NONE) s_state.has_notification = false;
    hal_mutex_unlock(&s_lock);
    if (link == PHONE_NONE) ancs_reader_reset(&s_reader);
}

static void log_source(const ancs_source_t *s) {
    char line[48];
    int len = snprintf(line, sizeof(line), "%s %s #%lu",
                       s->event == ANCS_EVENT_REMOVED ? "removed" : "added",
                       ancs_category_name(s->category), (unsigned long)s->uid);
    if (len <= 0 || (size_t)len >= sizeof(line)) return;
    APP_LOGI("ANCS received: %s", line);
    hal_ble_phone_log(line, (size_t)len);  // the app logs it too
}

static void handle_source(const ancs_source_t *s) {
    log_source(s);
    if (s->event == ANCS_EVENT_REMOVED) {
        hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
        if (s_state.has_notification && s_shown_uid == s->uid) {
            s_state.has_notification = false;  // read or dismissed on the phone
        }
        hal_mutex_unlock(&s_lock);
        return;
    }
    // Added: ask for its text, which comes back on the Data Source
    s_pending[s_pending_next % PENDING_MAX].uid = s->uid;
    s_pending[s_pending_next % PENDING_MAX].category = s->category;
    s_pending_next++;
    uint8_t cmd[ANCS_COMMAND_LEN];
    size_t len = ancs_request(s->uid, cmd, sizeof(cmd));
    int err = hal_ble_ancs_command(cmd, len);
    if (err != HAL_OK) {
        APP_LOGW("notification text not asked for: %s", hal_err_str(err));
    }
}

static uint8_t pending_category(uint32_t uid) {
    for (unsigned i = 0; i < PENDING_MAX; i++) {
        if (s_pending[i].uid == uid) return s_pending[i].category;
    }
    return ANCS_CATEGORY_OTHER;
}

static void handle_data(const msg_t *m) {
    int64_t now = hal_now_us();
    if (now - s_data_at_us > DATA_STALE_US) {
        ancs_reader_reset(&s_reader);  // leftovers of an answer that lost a piece
    }
    s_data_at_us = now;
    static ancs_notification_t n;  // task_phone only; keeps it off the stack
    if (!ancs_reader_feed(&s_reader, m->data, m->len, &n)) return;

    uint8_t category = pending_category(n.uid);
    hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
    s_state.has_notification = true;
    s_state.notification_seq++;
    s_state.category = category;
    text_simplify(n.title, s_state.title, sizeof(s_state.title));
    text_simplify(n.message, s_state.message, sizeof(s_state.message));
    s_shown_uid = n.uid;
    s_shown_at_us = now;
    hal_mutex_unlock(&s_lock);
    APP_LOGI("notification: %s", ancs_category_name(category));  // not the text: private
}

void task_phone(void *params) {
    (void)params;
    static msg_t m;  // ~240 bytes, kept off the stack
    while (1) {
        if (hal_queue_receive(&s_msgs, &m, HAL_WAIT_FOREVER) != HAL_OK) continue;
        switch ((msg_kind_t)m.kind) {
        case MSG_LINK: handle_link(&m); break;
        case MSG_SOURCE: handle_source(&m.source); break;
        case MSG_DATA: handle_data(&m); break;
        }
    }
}

// --- Display and buttons ----------------------------------------------------

phone_state_t phone_state(void) {
    int64_t now = hal_now_us();
    hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
    if (s_state.has_notification && s_state.category != ANCS_CATEGORY_INCOMING_CALL &&
        now - s_shown_at_us > SHOW_FOR_US) {
        s_state.has_notification = false;
    }
    phone_state_t st = s_state;
    hal_mutex_unlock(&s_lock);
    return st;
}

void phone_dismiss(void) {
    hal_mutex_lock(&s_lock, HAL_WAIT_FOREVER);
    s_state.has_notification = false;
    hal_mutex_unlock(&s_lock);
}
