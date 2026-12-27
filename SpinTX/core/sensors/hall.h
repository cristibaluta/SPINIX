// This is a hall sensor

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "hal_gpio.h"

typedef struct {
    volatile int64_t last_pulse_time;
    volatile int64_t interval_us;
    volatile uint32_t pulses;  // since init, wraps
    bool enabled;
} hall_sensor_t;

// `sensor` must stay valid while the interrupt is enabled (use static storage).
// Returns false if the board has no such pin or configuration failed.
bool hall_sensor_init(hall_sensor_t *sensor, hal_pin_t pin);

// Returns true and writes the last pulse interval if the sensor is turning,
// false if it is disabled, has seen fewer than two pulses, or no pulse for timeout_us.
bool hall_sensor_get_interval_us(hall_sensor_t *sensor, int64_t timeout_us, int64_t *interval_us);

// Pulses since init (wraps; subtract two readings as uint32_t).
uint32_t hall_sensor_pulses(const hall_sensor_t *sensor);
