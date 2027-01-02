#include "sensor_status.h"

#include <stdint.h>

enum { PENDING, OK, FAILED };

// One byte per sensor, each written by one task: no lock needed.
static volatile uint8_t s_status[SENSOR_STATUS_COUNT];

static const char *const s_names[SENSOR_STATUS_COUNT] = {
    [SENSOR_STATUS_ENV] = "temperature/humidity",
    [SENSOR_STATUS_BARO] = "pressure",
    [SENSOR_STATUS_GPS] = "GPS",
    [SENSOR_STATUS_MAG] = "magnetometer",
};

void sensor_status_report(sensor_status_id_t id, bool ok) {
    if (id < SENSOR_STATUS_COUNT) s_status[id] = ok ? OK : FAILED;
}

bool sensor_status_counts(unsigned *ok, unsigned *failed) {
    *ok = 0;
    *failed = 0;
    for (int i = 0; i < SENSOR_STATUS_COUNT; i++) {
        if (s_status[i] == OK) (*ok)++;
        if (s_status[i] == FAILED) (*failed)++;
    }
    return *ok + *failed == SENSOR_STATUS_COUNT;
}

const char *sensor_status_name(sensor_status_id_t id) {
    return id < SENSOR_STATUS_COUNT ? s_names[id] : "?";
}

bool sensor_status_reported(sensor_status_id_t id) {
    return id < SENSOR_STATUS_COUNT && s_status[id] != PENDING;
}
