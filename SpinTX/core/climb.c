#include "climb.h"

void climb_update(climb_t *c, float altitude_m) {
    if (!c->has_base) {
        c->has_base = true;
        c->base_m = altitude_m;
        return;
    }
    float change = altitude_m - c->base_m;
    if (change >= CLIMB_THRESHOLD_M) {
        c->ascent_m += change;
        c->base_m = altitude_m;
    } else if (-change >= CLIMB_THRESHOLD_M) {
        c->descent_m -= change;
        c->base_m = altitude_m;
    }
}
