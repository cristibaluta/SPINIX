#pragma once

// Implemented by each platform. Called once by the target's entry point before
// app_start(): SDK-level init that core must not know about (GPIO ISR service,
// I2C bus, NVS, ...). Failures are logged; the app still starts.
void platform_init(void);
