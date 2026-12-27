#pragma once

#include <stdbool.h>

void task_rgb_led(void *params);

// A phone connected (LED turns purple) or left (back to the colour from before).
// Safe from the BLE stack's context.
void rgb_led_phone_connected(bool connected);
