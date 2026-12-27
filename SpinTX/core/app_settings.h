#pragma once

#include <stdint.h>
#include <stdbool.h>

// Persistent user settings (named app_settings: Zephyr owns the settings_ prefix).
typedef void (*app_settings_cb_t)(void);

void app_settings_init(void);
void app_settings_add_callback(app_settings_cb_t callback);

float app_settings_get_wheel_diameter(void);
void app_settings_set_wheel_diameter(float diameter);