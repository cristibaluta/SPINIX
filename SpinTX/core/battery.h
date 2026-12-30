// Charge level of a single-cell LiPo, estimated from its voltage.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "data.h"
#include "hal_battery.h"

typedef struct {
    bool valid;
    uint8_t percent;
    battery_state_t state;
    float millivolts;  // smoothed
} battery_t;

// Start from a zeroed battery_t and feed it every reading. `valid` is false while no
// battery is measured.
void battery_update(battery_t *battery, const hal_battery_reading_t *reading);
