#pragma once

#include <stdbool.h>
#include <stdint.h>

// QST QMC5883L magnetometer (the compass of the GEP-M10-DQ GPS module), I2C 0x0D.
// Measures continuously at 10 Hz in the +-8 gauss range: 3000 counts per gauss.
// The QMC5883P (I2C 0x2C) some modules carry instead is a different chip: not found.

// False if the chip doesn't answer.
bool qmc5883l_init(void);

// Latest field, raw counts. HAL_ERR_IO on a bus error or when an axis overflowed.
int qmc5883l_read(int16_t xyz[3]);
