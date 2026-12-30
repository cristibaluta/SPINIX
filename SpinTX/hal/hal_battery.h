#pragma once

#include "hal_types.h"

// The board's battery, if it has one and can measure it.
typedef struct {
    uint16_t millivolts;  // at the battery terminals
    bool charging;        // the charger is charging it
    bool external_power;  // powered from USB
} hal_battery_reading_t;

// HAL_ERR_NODEV on a board without battery monitoring.
int hal_battery_init(void);
int hal_battery_read(hal_battery_reading_t *out);
