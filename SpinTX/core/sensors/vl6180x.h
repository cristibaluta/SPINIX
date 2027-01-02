#pragma once

#include <stdbool.h>
#include <stdint.h>

// ST VL6180X time-of-flight distance sensor (TOF050C module), I2C 0x29, 0-255 mm.

#define VL6180X_NO_TARGET 255  // nothing in range, or the measurement failed

// Loads ST's recommended settings and starts measuring every 10 ms.
// False if the chip doesn't answer.
bool vl6180x_init(void);

// HAL_OK and *mm when a new measurement is ready; HAL_ERR_TIMEOUT if there is none yet.
int vl6180x_read(uint8_t *mm);
