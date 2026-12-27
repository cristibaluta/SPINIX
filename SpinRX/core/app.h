#pragma once

// Portable application entry. The target calls platform_init() first, then this.
// Starts every task; returns once they are running.
void app_start(void);
