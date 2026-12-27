#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "hal_ble.h"
#include "spinix_broadcast.h"

// Listens to the SpinTX broadcast. Binds to one SpinTX: the first one heard close by
// (it has to be held next to SpinRX), remembered across restarts until unbound.

typedef enum {
    LINK_SEARCHING,  // not bound: waiting for a SpinTX close by
    LINK_LIVE,       // bound, values are fresh
    LINK_LOST,       // bound, nothing heard for a while
} link_state_t;

typedef struct {
    link_state_t link;
    bool has_values;            // something was received since bound; `values` is the latest
    spinix_broadcast_t values;
    int8_t rssi;                // of the latest packet, dBm
    bool time_valid;            // a time was received; `time_unix_s` keeps running from it
    int64_t time_unix_s;        // now, UTC
} rx_state_t;

// Once, before the tasks start: loads the binding.
void receiver_init(void);
void task_receiver(void *params);
// hal_ble on_adv callback (BLE stack context).
void receiver_on_adv(const hal_ble_addr_t *addr, int8_t rssi, const uint8_t *ad, size_t len);

rx_state_t receiver_state(void);
// Forgets the SpinTX and binds to the next one heard close by.
void receiver_unbind(void);
