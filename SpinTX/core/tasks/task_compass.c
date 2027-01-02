#include "task_compass.h"

#include <math.h>
#include <stdlib.h>

#include "data.h"
#include "hal_log.h"
#include "hal_os.h"
#include "qmc5883l.h"
#include "sensor_status.h"

APP_LOG_MODULE(compass);

#define PERIOD_MS 1000

// The module must lie flat. HEADING_OFFSET_DEG turns its X axis to the bike's forward
// direction (0 when the X axis points forward).
#define HEADING_OFFSET_DEG 0.0f
// Calibration: the bike's steel and the wiring shift the field (hard iron). The centre
// of the lowest and highest readings of each axis is that shift, so the heading is
// valid only once X and Y have both swung this much: after a turn of the bike.
// 600 counts = 0.2 gauss; the horizontal Earth field is 0.2-0.4 gauss.
#define MIN_SPAN 600
// Publish only changes this big: sensor noise would otherwise change the heading
// every second and add it to every track line.
#define HEADING_STEP_DEG 5

typedef struct {
    int16_t min[2];
    int16_t max[2];
    bool started;
} calibration_t;

static void calibration_add(calibration_t *c, const int16_t xyz[3]) {
    for (int i = 0; i < 2; i++) {
        if (!c->started || xyz[i] < c->min[i]) c->min[i] = xyz[i];
        if (!c->started || xyz[i] > c->max[i]) c->max[i] = xyz[i];
    }
    c->started = true;
}

// Degrees clockwise from magnetic north, or -1 while not calibrated.
static int heading_deg(const calibration_t *c, const int16_t xyz[3]) {
    float v[2];
    for (int i = 0; i < 2; i++) {
        int span = c->max[i] - c->min[i];
        if (span < MIN_SPAN) return -1;
        float centre = (c->max[i] + c->min[i]) / 2.0f;
        v[i] = (xyz[i] - centre) / span;  // also evens out the two axes' gain
    }
    float deg = atan2f(v[1], v[0]) * (180.0f / 3.14159265f) + HEADING_OFFSET_DEG;
    int h = (int)lroundf(deg) % 360;
    return h < 0 ? h + 360 : h;
}

static int angle_diff(int a, int b) {
    int d = abs(a - b) % 360;
    return d > 180 ? 360 - d : d;
}

// Owns the magnetometer of the GPS module: the heading.
void task_compass(void *params) {
    (void)params;
    APP_LOGI("------- init task compass");

    bool found = qmc5883l_init();
    sensor_status_report(SENSOR_STATUS_MAG, found);
    if (!found) {
        APP_LOGW("magnetometer (QMC5883L) not responding, no heading");
        hal_task_exit();
        return;
    }
    APP_LOGI("magnetometer (QMC5883L) found; heading after the first turn");

    calibration_t cal = {0};
    int published = -1;
    while (1) {
        hal_sleep_ms(PERIOD_MS);

        int16_t xyz[3];
        int err = qmc5883l_read(xyz);
        if (err != HAL_OK) {
            APP_LOGE("read failed: %s", hal_err_str(err));
            data_clear_heading();
            published = -1;
            continue;
        }
        calibration_add(&cal, xyz);
        int h = heading_deg(&cal, xyz);
        if (h < 0) continue;
        if (published < 0) APP_LOGI("calibrated, heading %d deg", h);
        if (published < 0 || angle_diff(h, published) >= HEADING_STEP_DEG) {
            data_set_heading((uint16_t)h);
            published = h;
        }
    }
}
