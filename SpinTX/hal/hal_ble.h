#pragma once

#include "hal_types.h"

// One GATT service with one characteristic (write + notify/indicate), same 128-bit UUIDs
// on every platform. ESP: NimBLE. nRF: Zephyr Bluetooth.
//   service         25AE1441-05D3-4C5B-8281-93D4E07420CF
//   characteristic  25AE1442-05D3-4C5B-8281-93D4E07420CF  read (empty), write, notify, indicate
// Advertising: flags + service UUID; the device name is in the scan response.
// (Not named ble_transport_*: NimBLE already uses that prefix.)
typedef uint16_t hal_ble_conn_t;

// Both callbacks run in the BLE stack's context: copy what you need and return quickly
// (e.g. hal_queue_send with timeout 0). `data` is not NUL-terminated.
typedef void (*hal_ble_rx_cb_t)(hal_ble_conn_t conn, const uint8_t *data, size_t len);
typedef void (*hal_ble_conn_cb_t)(hal_ble_conn_t conn, bool connected);

int hal_ble_init(const char *device_name, hal_ble_rx_cb_t rx_cb, hal_ble_conn_cb_t conn_cb);
// True if the peer enabled notifications or indications on the characteristic.
bool hal_ble_subscribed(hal_ble_conn_t conn);
// Sends a value update the way the peer subscribed: an indication if it enabled
// indications (blocks until acknowledged), otherwise a notification (blocks until
// queued; iOS CoreBluetooth enables notifications). HAL_ERR_INVALID if the peer is not
// subscribed. len must be <= hal_ble_max_payload(conn). One caller at a time.
int hal_ble_send(hal_ble_conn_t conn, const uint8_t *data, size_t len);
// Largest value payload for this connection (negotiated ATT MTU - 3); 0 if not connected.
size_t hal_ble_max_payload(hal_ble_conn_t conn);

// Broadcast: a second advertising set, legacy PDUs (so every phone sees it), scannable
// but not connectable, that runs next to the connectable one, also while a phone is
// connected. Anyone can receive it without connecting (SpinRX does). `ad` is raw
// advertising data (AD structures); the device name goes in the scan response.
// The first call starts it; later calls replace the data. Call after hal_ble_init.
#define HAL_BLE_BROADCAST_MAX 31
int hal_ble_broadcast_set(const uint8_t *ad, size_t len);
