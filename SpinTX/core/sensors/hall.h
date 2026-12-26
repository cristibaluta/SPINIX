// This is a hall sensor

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    volatile int64_t last_pulse_time;
    volatile int64_t interval_us;
    int pin;  // < 0 means not connected
} hall_sensor_t;

// Requires the GPIO ISR service to be installed (done once in app_main).
// Returns false if the pin is not connected or configuration failed.
bool hall_sensor_init(hall_sensor_t *sensor, int pin);

// Returns true and writes the last pulse interval if the sensor is turning,
// false if it is disabled, has seen fewer than two pulses, or no pulse for timeout_us.
bool hall_sensor_get_interval_us(hall_sensor_t *sensor, int64_t timeout_us, int64_t *interval_us);