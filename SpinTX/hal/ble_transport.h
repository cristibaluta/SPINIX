#pragma once

#include "hal_types.h"

// One GATT service with one characteristic (write + indicate), same 128-bit UUIDs on
// every platform. ESP: wraps rc_ble (NimBLE). nRF: Zephyr GATT.
typedef uint16_t ble_conn_t;

// Both callbacks run in the BLE stack's context: copy what you need and return quickly
// (e.g. hal_queue_send with timeout 0). `data` is not NUL-terminated.
typedef void (*ble_rx_cb_t)(ble_conn_t conn, const uint8_t *data, size_t len);
typedef void (*ble_conn_cb_t)(ble_conn_t conn, bool connected);

int ble_transport_init(const char *device_name, ble_rx_cb_t rx_cb, ble_conn_cb_t conn_cb);
// Blocks until the peer acknowledges. len must be <= ble_transport_max_payload(conn).
int ble_transport_indicate(ble_conn_t conn, const uint8_t *data, size_t len);
// Largest indication payload for this connection (negotiated ATT MTU - 3).
size_t ble_transport_max_payload(ble_conn_t conn);
