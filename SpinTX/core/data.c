#include "data.h"
#include "hal_os.h"

#define LOCK_TIMEOUT_MS 100

static bike_data_t s_data = {0};
static hal_mutex_t s_mutex;

void data_init(void) {
    hal_mutex_init(&s_mutex);
}

void data_set_gps(float lat, float lon, float altitude, float speed_kmh) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.lat = lat;
        s_data.lon = lon;
        s_data.altitude = altitude;
        s_data.gps_speed_kmh = speed_kmh;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_temperature(float temp, float humidity) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.temperature = temp;
        s_data.humidity = humidity;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_barometer(float pressure) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.pressure = pressure;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_heart_rate(uint8_t hr) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.heart_rate = hr;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_wheel_speed(float speed_kmh) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.wheel_speed_kmh = speed_kmh;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_cadence(uint8_t cadence) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.cadence = cadence;
        hal_mutex_unlock(&s_mutex);
    }
}

// returns a full copy — caller works on the copy, not the live data
bike_data_t data_get_snapshot(void) {
    bike_data_t snapshot = {0};
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        snapshot = s_data;
        hal_mutex_unlock(&s_mutex);
    }
    return snapshot;
}
