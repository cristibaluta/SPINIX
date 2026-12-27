#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ancs.h"
#include "hal_ble.h"

// The phone link: pairing, and the iPhone's notifications (ANCS) to show.
// The BLE stack feeds it through the phone_on_* callbacks; task_phone asks the phone
// for each new notification's text.

typedef enum {
    PHONE_NONE,        // no phone connected
    PHONE_CONNECTING,  // connected, setting up encryption and notifications
    PHONE_PAIRING,     // first time: the user types `passkey` on the phone
    PHONE_READY,       // notifications arrive
    PHONE_NO_ANCS,     // connected, but the phone doesn't share notifications
} phone_link_t;

typedef struct {
    phone_link_t link;
    uint32_t passkey;           // PHONE_PAIRING: 000000-999999
    bool has_notification;      // one to show now
    uint32_t notification_seq;  // +1 for every new notification
    uint8_t category;           // ANCS_CATEGORY_*
    char title[ANCS_TITLE_MAX + 1];  // ready for the display fonts (text_simplify)
    char message[ANCS_MESSAGE_MAX + 1];
} phone_state_t;

// Once, before the tasks start.
void phone_init(void);
void task_phone(void *params);

phone_state_t phone_state(void);
// Hides the shown notification (it stays on the phone).
void phone_dismiss(void);

// hal_ble callbacks (BLE stack context)
void phone_on_link(hal_ble_phone_event_t event, uint32_t passkey);
void phone_on_ancs_source(const uint8_t *data, size_t len);
void phone_on_ancs_data(const uint8_t *data, size_t len);
