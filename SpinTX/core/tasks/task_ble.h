#pragma once

#include <stdbool.h>

void task_ble(void *param);

// True while a phone is connected. Any task.
bool ble_phone_connected(void);
