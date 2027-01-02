#pragma once
#include <stdbool.h>

// Startup result of every sensor that can be detected. Hall sensors and the presence
// sensor are plain inputs and can't be, so they aren't listed.
typedef enum {
    SENSOR_STATUS_ENV,   // temperature + humidity (task_weather)
    SENSOR_STATUS_BARO,  // pressure (task_weather)
    SENSOR_STATUS_GPS,   // NMEA data within the first seconds (task_gps)
    SENSOR_STATUS_MAG,   // magnetometer of the GPS module (task_compass)
    SENSOR_STATUS_COUNT,
} sensor_status_id_t;

// Called once per sensor by the task that owns it.
void sensor_status_report(sensor_status_id_t id, bool ok);

// Number of sensors reported as working / failed so far; true once all have reported.
bool sensor_status_counts(unsigned *ok, unsigned *failed);

const char *sensor_status_name(sensor_status_id_t id);
bool sensor_status_reported(sensor_status_id_t id);
