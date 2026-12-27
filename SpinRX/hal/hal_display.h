#pragma once

#include "hal_types.h"

// Black and white e-paper.
// Frame layout: HAL_DISPLAY_WIDTH * HAL_DISPLAY_HEIGHT pixels, 1 bit each, row by row
// from the top-left; the most significant bit is the leftmost pixel; 1 = white, 0 = black.
#define HAL_DISPLAY_WIDTH  200
#define HAL_DISPLAY_HEIGHT 200
#define HAL_DISPLAY_FRAME_BYTES (HAL_DISPLAY_WIDTH * HAL_DISPLAY_HEIGHT / 8)

typedef enum {
    HAL_DISPLAY_FULL,     // slow (~2 s), flashes; clears the ghosting partial updates leave
    HAL_DISPLAY_PARTIAL,  // fast (<1 s), no flashing
} hal_display_refresh_t;

int hal_display_init(void);
// Shows `frame` (HAL_DISPLAY_FRAME_BYTES). Blocks until the panel has finished; `frame`
// may be reused when it returns.
int hal_display_show(const uint8_t *frame, hal_display_refresh_t refresh);
