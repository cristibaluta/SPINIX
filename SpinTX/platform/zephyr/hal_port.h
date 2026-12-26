#pragma once

// Zephyr implementation of the SDK-typed part of the HAL (see hal/hal_os.h, hal/hal_log.h).

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

typedef void (*hal_port_task_fn_t)(void *arg);

typedef struct {
    struct k_thread thread;
    k_thread_stack_t *stack;
    size_t stack_size;
    hal_port_task_fn_t fn;
    void *arg;
} hal_task_t;

#define HAL_TASK_DEFINE(id, stack_bytes)                     \
    static K_THREAD_STACK_DEFINE(id##_stack, stack_bytes);   \
    static hal_task_t id = {                                 \
        .stack = id##_stack,                                 \
        .stack_size = K_THREAD_STACK_SIZEOF(id##_stack),     \
    }

typedef struct k_mutex hal_mutex_t;

typedef struct {
    struct k_msgq msgq;
    char *buffer;
    size_t item_size;
    uint32_t length;
} hal_queue_t;

#define HAL_QUEUE_DEFINE(id, item_sz, len)                   \
    static char __aligned(4) id##_buf[(item_sz) * (len)];    \
    static hal_queue_t id = {                                \
        .buffer = id##_buf,                                  \
        .item_size = (item_sz),                              \
        .length = (len),                                     \
    }

// Zephyr runs ISRs from flash; nothing special needed.
#define HAL_ISR_ATTR

#define APP_LOG_MODULE(name) LOG_MODULE_REGISTER(name, LOG_LEVEL_INF)
#define APP_LOGE(...) LOG_ERR(__VA_ARGS__)
#define APP_LOGW(...) LOG_WRN(__VA_ARGS__)
#define APP_LOGI(...) LOG_INF(__VA_ARGS__)
#define APP_LOGD(...) LOG_DBG(__VA_ARGS__)
