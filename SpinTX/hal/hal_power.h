#pragma once

#include "hal_types.h"

// Deep sleep, woken up by motion. Needs a motion sensor wired to a wake-up pin (the
// IMU of the XIAO nRF52840 Sense); boards without one never sleep.

// Finds the motion sensor and starts motion detection. HAL_ERR_NODEV if there is none.
int hal_power_init(void);

// True if the board moved since the last call. Call about once a second.
bool hal_power_moved(void);

// Switches the external parts and the status LED off, arms the wake-up on motion and
// turns the MCU off. Does not return: waking up restarts the firmware.
void hal_power_off(void);
