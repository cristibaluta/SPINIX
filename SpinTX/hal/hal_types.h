#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Every HAL function returns 0 on success or a negative HAL_ERR_* code.
// Functions that return a count (bytes read, file handle) return it as a value >= 0.
enum {
    HAL_OK                =  0,
    HAL_ERR_NODEV         = -1,  // hardware absent, not responding, or not assigned on this board
    HAL_ERR_TIMEOUT       = -2,
    HAL_ERR_IO            = -3,  // bus or driver error
    HAL_ERR_INVALID       = -4,  // bad argument
    HAL_ERR_NOT_FOUND     = -5,  // key or file does not exist
    HAL_ERR_NO_SPACE      = -6,  // queue, buffer or storage full
    HAL_ERR_NOT_SUPPORTED = -7,
};

#define HAL_WAIT_FOREVER UINT32_MAX

const char *hal_err_str(int err);
