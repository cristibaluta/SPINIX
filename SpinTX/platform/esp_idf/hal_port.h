#pragma once

// ESP-IDF implementation of the SDK-typed part of the HAL (see hal/hal_os.h, hal/hal_log.h).

#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

typedef struct {
    StaticTask_t tcb;
    StackType_t *stack;
    uint32_t stack_depth;  // in StackType_t units
} hal_task_t;

#define HAL_TASK_DEFINE(id, stack_bytes)                                        \
    static StackType_t id##_stack[(stack_bytes) / sizeof(StackType_t)];         \
    static hal_task_t id = {                                                    \
        .stack = id##_stack,                                                    \
        .stack_depth = (stack_bytes) / sizeof(StackType_t),                     \
    }

typedef struct {
    StaticSemaphore_t buffer;
    SemaphoreHandle_t handle;
} hal_mutex_t;

typedef struct {
    StaticQueue_t buffer;
    uint8_t *storage;
    size_t item_size;
    uint32_t length;
    QueueHandle_t handle;
} hal_queue_t;

#define HAL_QUEUE_DEFINE(id, item_sz, len)                   \
    static uint8_t id##_storage[(item_sz) * (len)];          \
    static hal_queue_t id = {                                \
        .storage = id##_storage,                             \
        .item_size = (item_sz),                              \
        .length = (len),                                     \
    }

// Interrupt handlers and what they call must be in IRAM so they still run while the
// flash cache is disabled (flash writes).
#define HAL_ISR_ATTR IRAM_ATTR

#define APP_LOG_MODULE(name) static const char *const APP_LOG_TAG __attribute__((unused)) = #name
#define APP_LOGE(...) ESP_LOGE(APP_LOG_TAG, __VA_ARGS__)
#define APP_LOGW(...) ESP_LOGW(APP_LOG_TAG, __VA_ARGS__)
#define APP_LOGI(...) ESP_LOGI(APP_LOG_TAG, __VA_ARGS__)
#define APP_LOGD(...) ESP_LOGD(APP_LOG_TAG, __VA_ARGS__)
