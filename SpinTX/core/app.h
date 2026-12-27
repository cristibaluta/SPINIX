#pragma once

// Portable application entry. The target calls platform_init() first, then this.
// Loads settings and starts every task; returns once they are running.
void app_start(void);
