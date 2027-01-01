#pragma once

#include "hal_types.h"

// SpinRX's BLE stack, three jobs at once:
//  - observer: listens to advertisements all the time (the SpinTX broadcast)
//  - peripheral: advertises as `name` for the phone app, one connection at a time.
//    The link is always encrypted: the first time it is paired with a passkey that
//    SpinRX shows and the user types on the phone; the bond is kept across restarts.
//    GATT: service 25AE1451-05D3-4C5B-8281-93D4E07420CF with three characteristics:
//    25AE1452-..., readable only once paired (value 1): the app reads it to confirm;
//    25AE1453-..., the firmware version as text, e.g. "1.0";
//    25AE1454-..., notifies a line of text per ANCS event, for the app's log (category
//    and id only, never the notification's text).
//  - ANCS client: on an encrypted link, subscribes to the iPhone's Apple Notification
//    Center Service and passes its raw data on (parsed in core/ancs.h)
// All callbacks run in the BLE stack's context: copy what you need and return quickly.

typedef struct {
    uint8_t type;    // 0 = public, 1 = random (as on air)
    uint8_t val[6];  // little-endian, as on air
} hal_ble_addr_t;

typedef enum {
    HAL_BLE_PHONE_DISCONNECTED,
    HAL_BLE_PHONE_CONNECTED,   // not encrypted yet
    HAL_BLE_PHONE_PASSKEY,     // pairing: show `passkey` (000000-999999) until SECURED
    HAL_BLE_PHONE_SECURED,     // encrypted, paired now or before
    HAL_BLE_PHONE_ANCS_READY,  // subscribed: ANCS data will arrive
    HAL_BLE_PHONE_NO_ANCS,     // not offered (not an iPhone, or the user didn't allow it)
} hal_ble_phone_event_t;

typedef struct {
    // Every complete advertisement heard (legacy and extended).
    void (*on_adv)(const hal_ble_addr_t *addr, int8_t rssi, const uint8_t *ad, size_t len);
    void (*on_phone)(hal_ble_phone_event_t event, uint32_t passkey);
    // One ANCS Notification Source notification (8 bytes).
    void (*on_ancs_source)(const uint8_t *data, size_t len);
    // One ANCS Data Source notification: a piece of the answer to a command.
    void (*on_ancs_data)(const uint8_t *data, size_t len);
} hal_ble_callbacks_t;

// Starts the stack, scanning and advertising. Call once; `firmware_version` and `cb`
// must stay valid.
int hal_ble_start(const char *name, const char *firmware_version, const hal_ble_callbacks_t *cb);

// Writes a command to the ANCS Control Point (after HAL_BLE_PHONE_ANCS_READY).
// HAL_ERR_NODEV when there is no ANCS link. Any task.
int hal_ble_ancs_command(const uint8_t *data, size_t len);

// Sends a line of text to the app on the phone, for its log (25AE1454-...).
// HAL_ERR_NODEV when the app isn't subscribed. Any task.
int hal_ble_phone_log(const char *text, size_t len);
