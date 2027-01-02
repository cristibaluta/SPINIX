#include "hal_power.h"

#include "esp_sleep.h"

// No motion sensor is wired for wake-up on the ESP32-C3 board: SpinTX stays on.

int hal_power_init(void) {
    return HAL_ERR_NODEV;
}

bool hal_power_moved(void) {
    return false;
}

void hal_power_off(void) {
    esp_deep_sleep_start();  // no wake-up source: only a reset wakes it
}
