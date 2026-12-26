#pragma once

#include "hal_types.h"

// Environment sensors on I2C. The board may have none of them: sensors_init() probes
// each one and the read functions return HAL_ERR_NODEV for a sensor that wasn't found.
typedef enum {
    SENSOR_ENV  = 1u << 0,  // temperature + humidity (AHT20)
    SENSOR_BARO = 1u << 1,  // pressure (DPS310)
} sensor_id_t;

// Returns a mask of the sensor_id_t values that responded. Never fails.
uint32_t sensors_init(void);
int sensors_env_read(float *temp_c, float *humidity_pct);
int sensors_baro_read(float *pressure_hpa);
