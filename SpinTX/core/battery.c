#include "battery.h"

#include <stddef.h>
#include <stdlib.h>

#define PRESENT_MIN_MV 2500  // below this there is no battery
#define SMOOTHING 0.1f       // weight of a new reading
#define PERCENT_STEP 2       // smaller changes are noise

// Typical LiPo at a light load, highest voltage first.
static const struct {
    uint16_t mv;
    uint8_t percent;
} curve[] = {
    {4150, 100}, {4050, 90}, {3970, 80}, {3910, 70}, {3860, 60}, {3820, 50},
    {3790, 40},  {3760, 30}, {3720, 20}, {3680, 10}, {3500, 5},  {3300, 0},
};

static uint8_t percent_of(float mv) {
    const size_t count = sizeof(curve) / sizeof(curve[0]);
    if (mv >= curve[0].mv) return curve[0].percent;
    for (size_t i = 1; i < count; i++) {
        if (mv >= curve[i].mv) {
            float t = (mv - curve[i].mv) / (float)(curve[i - 1].mv - curve[i].mv);
            return (uint8_t)(curve[i].percent + t * (curve[i - 1].percent - curve[i].percent) + 0.5f);
        }
    }
    return curve[count - 1].percent;
}

void battery_update(battery_t *battery, const hal_battery_reading_t *reading) {
    if (reading->millivolts < PRESENT_MIN_MV) {
        battery->valid = false;
        return;
    }
    battery_state_t state = reading->charging         ? BATTERY_CHARGING
                            : reading->external_power ? BATTERY_FULL
                                                      : BATTERY_DISCHARGING;
    // The voltage jumps when the charger starts or stops: don't smooth across that.
    bool restart = !battery->valid || state != battery->state;
    if (restart) {
        battery->millivolts = reading->millivolts;
    } else {
        battery->millivolts += SMOOTHING * ((float)reading->millivolts - battery->millivolts);
    }

    uint8_t percent = state == BATTERY_FULL ? 100 : percent_of(battery->millivolts);
    // Charging raises the voltage: only the charger knows when it's full.
    if (state == BATTERY_CHARGING && percent > 99) percent = 99;

    if (restart || percent == 0 || percent == 100 ||
        abs((int)percent - (int)battery->percent) >= PERCENT_STEP) {
        battery->percent = percent;
    }
    battery->state = state;
    battery->valid = true;
}
