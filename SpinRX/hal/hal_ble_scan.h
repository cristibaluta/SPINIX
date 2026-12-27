#pragma once

#include "hal_types.h"

// BLE observer: listens to advertisements, never connects or advertises.

typedef struct {
    uint8_t type;    // 0 = public, 1 = random (as on air)
    uint8_t val[6];  // little-endian, as on air
} hal_ble_addr_t;

// Called for every complete advertisement heard (legacy and extended).
// Runs in the BLE stack's context: copy what you need and return quickly.
typedef void (*hal_ble_adv_cb_t)(const hal_ble_addr_t *addr, int8_t rssi,
                                 const uint8_t *ad, size_t len);

// Starts the BLE stack and scans passively, without end. Call once.
int hal_ble_scan_start(hal_ble_adv_cb_t cb);
