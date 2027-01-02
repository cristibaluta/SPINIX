#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    BATTERY_DISCHARGING = 0,
    BATTERY_CHARGING,
    BATTERY_FULL,  // on USB, not charging
} battery_state_t;

// Latest value of every sensor. Each group has exactly one writer task; *_valid is
// false while the value is unknown (no GPS fix, sensor missing or failing).
typedef struct {
    // task_gps
    bool gps_valid;
    double lat_deg;   // + north
    double lon_deg;   // + east
    float altitude_m; // above mean sea level
    float gps_speed_kmh;
    // task_gps; keeps running on the system clock between GPS updates
    bool time_valid;
    int64_t time_unix_s;  // UTC
    // task_speed_cadence (hall sensors can't be detected: always valid)
    float wheel_speed_kmh;
    uint8_t cadence_rpm;
    // task_weather
    bool env_valid;
    float temperature_c;
    float humidity_pct;
    bool baro_valid;
    float pressure_hpa;
    uint8_t heart_rate;
    // Since SpinTX started. distance: task_speed_cadence; ascent/descent: task_gps
    float distance_m;
    float ascent_m;
    float descent_m;
    // task_battery; invalid on boards without a battery
    bool battery_valid;
    uint8_t battery_percent;
    battery_state_t battery_state;
    // task_compass; degrees clockwise from magnetic north, 0-359
    bool heading_valid;
    uint16_t heading_deg;
} bike_data_t;

typedef enum {
    LED_COLOR_NONE = 0,
    LED_COLOR_RED,
    LED_COLOR_GREEN,
    LED_COLOR_BLUE,
    LED_COLOR_ORANGE,
    LED_COLOR_PURPLE,
} led_color_t;

extern volatile led_color_t g_led_color;

// call once at startup before any task starts
void data_init(void);

void data_set_gps(double lat_deg, double lon_deg, float altitude_m, float speed_kmh);
void data_clear_gps(void);
void data_set_time(int64_t unix_s);
void data_set_temperature(float temperature_c, float humidity_pct);
void data_clear_temperature(void);
void data_set_barometer(float pressure_hpa);
void data_clear_barometer(void);
void data_set_heart_rate(uint8_t hr);
void data_set_wheel_speed(float speed_kmh);
void data_set_cadence(uint8_t cadence_rpm);
void data_add_distance(float meters);
void data_set_climb(float ascent_m, float descent_m);
void data_set_battery(uint8_t percent, battery_state_t state);
void data_clear_battery(void);
void data_set_heading(uint16_t heading_deg);
void data_clear_heading(void);

// Returns a copy of the data
bike_data_t data_get_snapshot(void);
