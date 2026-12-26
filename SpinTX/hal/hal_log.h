#pragma once

/*
 * Logging, implemented by the platform's hal_port.h:
 *   APP_LOG_MODULE(name)              once per .c file, before any APP_LOGx; `name` is a bare identifier
 *   APP_LOGE/W/I/D(fmt, ...)          printf-style, no trailing newline. Not for use in interrupts.
 */
#include "hal_port.h"

#if !defined(APP_LOG_MODULE) || !defined(APP_LOGE) || !defined(APP_LOGW) || \
    !defined(APP_LOGI) || !defined(APP_LOGD)
#error "hal_port.h must define APP_LOG_MODULE and APP_LOGE/W/I/D"
#endif
