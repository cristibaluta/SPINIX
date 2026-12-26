#pragma once

#include "hal_types.h"

// Status LED. ESP: one WS2812 pixel. XIAO nRF52840: three on/off LEDs, so each channel
// is on when its value is >= 128.
int hal_led_init(void);  // HAL_ERR_NODEV if the board has no status LED
int hal_led_set_rgb(uint8_t r, uint8_t g, uint8_t b);
