// Human presence sensor 2.4Ghz

#pragma once

#include <stdbool.h>

// Returns false if the board has no presence pin.
bool configure_presence_sensor(void);
// 1 = someone present, 0 = nobody, negative HAL error.
int get_presence_level(void);
