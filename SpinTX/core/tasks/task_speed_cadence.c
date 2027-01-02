#include "task_speed_cadence.h"

#include "data.h"
#include "hal_log.h"
#include "hal_os.h"
#include "hall.h"
#include "app_settings.h"
#include "vl6180x.h"

APP_LOG_MODULE(speed_cadence);

#define PI_F 3.14159265f
#define PERIOD_MS 1000

//  The time in microseconds after the last pulse before you consider the wheel or crank as stopped.
#define WHEEL_STOPPED_TIMEOUT_US 3000000  // 3 seconds → below ~2.5 km/h
#define CRANK_STOPPED_TIMEOUT_US 3000000  // 3 seconds → below ~20 RPM

// Cadence from the VL6180X distance sensor aimed at the crank arm, if it answers; the
// crank hall sensor otherwise. Each time the arm comes closer than ARM_NEAR_MM after
// having been farther than ARM_FAR_MM (or out of range) is one revolution. Set them
// for the mounting: the arm must pass well inside ARM_NEAR_MM, and nothing else
// (foot, shoe) closer than ARM_FAR_MM.
#define ARM_NEAR_MM 80
#define ARM_FAR_MM  110
#define TOF_POLL_MS 5  // the sensor measures every 10 ms

static volatile float s_circumference = 0.0f;

static void on_settings_changed(void) {
    float diameter = app_settings_get_wheel_diameter();
    s_circumference = PI_F * diameter;
    APP_LOGI("wheel diameter=%.2fm circumference=%.3fm", (double)diameter, (double)s_circumference);
}

static void poll_crank_distance(hall_sensor_t *crank, bool *arm_near) {
    uint8_t mm;
    if (vl6180x_read(&mm) != HAL_OK) return;
    if (!*arm_near && mm < ARM_NEAR_MM) {
        *arm_near = true;
        hall_sensor_pulse(crank);
    } else if (*arm_near && mm > ARM_FAR_MM) {
        *arm_near = false;
    }
}

void task_speed_cadence(void *params) {
    APP_LOGI("------- init task speed/cadence");

    app_settings_add_callback(on_settings_changed);
    on_settings_changed();  // init with current value

    // static: the GPIO interrupt keeps a pointer to these
    static hall_sensor_t wheel = {0};
    static hall_sensor_t crank = {0};
    hall_sensor_init(&wheel, HAL_PIN_WHEEL);
    bool crank_distance = vl6180x_init();
    if (crank_distance) {
        APP_LOGI("cadence: VL6180X distance sensor");
        hall_sensor_init_polled(&crank);
    } else {
        APP_LOGI("cadence: no VL6180X, crank hall sensor");
        hall_sensor_init(&crank, HAL_PIN_CRANK);
    }
    bool arm_near = false;
    uint32_t wheel_pulses = hall_sensor_pulses(&wheel);

    while (1) {
        if (crank_distance) {
            int64_t end = hal_now_us() + PERIOD_MS * 1000LL;
            while (hal_now_us() < end) {
                poll_crank_distance(&crank, &arm_near);
                hal_sleep_ms(TOF_POLL_MS);
            }
        } else {
            hal_sleep_ms(PERIOD_MS);
        }

        uint32_t pulses = hall_sensor_pulses(&wheel);
        data_add_distance((float)(uint32_t)(pulses - wheel_pulses) * s_circumference);
        wheel_pulses = pulses;

        float speed = 0.0f;
        float cadence = 0.0f;
        int64_t interval_us;

        if (hall_sensor_get_interval_us(&wheel, WHEEL_STOPPED_TIMEOUT_US, &interval_us)) {
            float rps = 1000000.0f / interval_us;
            speed = rps * s_circumference * 3.6f;
        }

        if (hall_sensor_get_interval_us(&crank, CRANK_STOPPED_TIMEOUT_US, &interval_us)) {
            float rps = 1000000.0f / interval_us;
            cadence = rps * 60.0f;
            if (cadence > UINT8_MAX) cadence = UINT8_MAX;  // stored as uint8_t
        }

        APP_LOGI("speed=%.1f km/h  cadence=%.0f rpm", (double)speed, (double)cadence);
        data_set_wheel_speed(speed);
        data_set_cadence((uint8_t)cadence);
    }
}
