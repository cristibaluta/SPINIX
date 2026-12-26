#include "hal_types.h"

const char *hal_err_str(int err) {
    switch (err) {
    case HAL_OK:                return "ok";
    case HAL_ERR_NODEV:         return "no device";
    case HAL_ERR_TIMEOUT:       return "timeout";
    case HAL_ERR_IO:            return "i/o error";
    case HAL_ERR_INVALID:       return "invalid argument";
    case HAL_ERR_NOT_FOUND:     return "not found";
    case HAL_ERR_NO_SPACE:      return "no space";
    case HAL_ERR_NOT_SUPPORTED: return "not supported";
    default:                    return "unknown error";
    }
}
