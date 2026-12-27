#pragma once

#include <stdbool.h>

// Total ascent/descent from successive altitudes, ignoring changes smaller than
// CLIMB_THRESHOLD_M (GPS altitude noise). Same rule as RideStats in the phone app.
#define CLIMB_THRESHOLD_M 3.0f

typedef struct {
    bool has_base;
    float base_m;  // altitude of the last counted change
    float ascent_m;
    float descent_m;
} climb_t;

void climb_update(climb_t *c, float altitude_m);
