#pragma once

#include "hal_types.h"

// Raw transfers on the external sensor I2C bus (the one with the AHT20 and the GPS
// module), for chips the SDK has no driver for. 7-bit addresses. Each call is one
// transaction and may run alongside the SDK sensor drivers and other tasks.
// HAL_ERR_NODEV if the board has no such bus; HAL_ERR_IO if the chip doesn't answer.

int hal_i2c_write(uint8_t addr, const uint8_t *data, size_t len);

// Writes `out` (usually a register address), then reads `in_len` bytes after a
// repeated start.
int hal_i2c_write_read(uint8_t addr, const uint8_t *out, size_t out_len, uint8_t *in, size_t in_len);
