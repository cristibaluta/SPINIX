#include "data.h"
#include "hal_os.h"

#define LOCK_TIMEOUT_MS 100

static bike_data_t s_data = {0};
static int64_t s_time_set_us;  // hal_now_us() when s_data.time_unix_s was set
static hal_mutex_t s_mutex;

void data_init(void) {
    hal_mutex_init(&s_mutex);
}

void data_set_gps(double lat_deg, double lon_deg, float altitude_m, float speed_kmh) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.gps_valid = true;
        s_data.lat_deg = lat_deg;
        s_data.lon_deg = lon_deg;
        s_data.altitude_m = altitude_m;
        s_data.gps_speed_kmh = speed_kmh;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_clear_gps(void) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.gps_valid = false;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_time(int64_t unix_s) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.time_valid = true;
        s_data.time_unix_s = unix_s;
        s_time_set_us = hal_now_us();
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_temperature(float temperature_c, float humidity_pct) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.env_valid = true;
        s_data.temperature_c = temperature_c;
        s_data.humidity_pct = humidity_pct;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_clear_temperature(void) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.env_valid = false;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_barometer(float pressure_hpa) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.baro_valid = true;
        s_data.pressure_hpa = pressure_hpa;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_clear_barometer(void) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.baro_valid = false;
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

void data_set_cadence(uint8_t cadence_rpm) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.cadence_rpm = cadence_rpm;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_add_distance(float meters) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.distance_m += meters;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_climb(float ascent_m, float descent_m) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.ascent_m = ascent_m;
        s_data.descent_m = descent_m;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_battery(uint8_t percent, battery_state_t state) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.battery_valid = true;
        s_data.battery_percent = percent;
        s_data.battery_state = state;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_clear_battery(void) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.battery_valid = false;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_set_heading(uint16_t heading_deg) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.heading_valid = true;
        s_data.heading_deg = heading_deg;
        hal_mutex_unlock(&s_mutex);
    }
}

void data_clear_heading(void) {
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        s_data.heading_valid = false;
        hal_mutex_unlock(&s_mutex);
    }
}

// returns a full copy — caller works on the copy, not the live data
bike_data_t data_get_snapshot(void) {
    bike_data_t snapshot = {0};
    if (hal_mutex_lock(&s_mutex, LOCK_TIMEOUT_MS) == HAL_OK) {
        snapshot = s_data;
        if (snapshot.time_valid) {
            snapshot.time_unix_s += (hal_now_us() - s_time_set_us) / 1000000;
        }
        hal_mutex_unlock(&s_mutex);
    }
    return snapshot;
}
