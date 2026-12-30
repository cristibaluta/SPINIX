#include "hal_battery.h"

// The ESP32-C3 board has no battery or charger.
int hal_battery_init(void) {
    return HAL_ERR_NODEV;
}

int hal_battery_read(hal_battery_reading_t *out) {
    (void)out;
    return HAL_ERR_NODEV;
}
