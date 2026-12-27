#pragma once

#include "hal_types.h"

/*
 * Each platform provides hal_port.h (platform/<sdk>/hal_port.h, on the include path) with:
 *   hal_task_t, hal_mutex_t, hal_queue_t        storage types
 *   HAL_TASK_DEFINE(id, stack_bytes)            static task storage, at file scope
 *   HAL_QUEUE_DEFINE(id, item_size, length)     static queue storage, at file scope
 *   HAL_ISR_ATTR                                attribute for code that runs in interrupts
 *   APP_LOG_MODULE, APP_LOGE/W/I/D              see hal_log.h
 */
#include "hal_port.h"

typedef enum {
    HAL_PRIO_LOW,
    HAL_PRIO_NORMAL,
    HAL_PRIO_HIGH,
} hal_prio_t;

typedef void (*hal_task_fn_t)(void *arg);

// Tasks. `task` must come from HAL_TASK_DEFINE. A task function must not return:
// loop forever or call hal_task_exit().
int hal_task_start(hal_task_t *task, const char *name, hal_task_fn_t fn, void *arg, hal_prio_t prio);
void hal_task_exit(void);
// Stack bytes the calling task has never used (high-water mark), to size stacks.
size_t hal_task_stack_unused(void);

void hal_sleep_ms(uint32_t ms);
// Monotonic time since boot. Safe in interrupts.
int64_t hal_now_us(void);

// Mutex. Not usable in interrupts.
int hal_mutex_init(hal_mutex_t *mutex);
int hal_mutex_lock(hal_mutex_t *mutex, uint32_t timeout_ms);  // HAL_OK or HAL_ERR_TIMEOUT
void hal_mutex_unlock(hal_mutex_t *mutex);

// Queue of fixed-size items, copied in and out. `queue` must come from HAL_QUEUE_DEFINE
// and be initialized once before use.
int hal_queue_init(hal_queue_t *queue);
int hal_queue_send(hal_queue_t *queue, const void *item, uint32_t timeout_ms);
int hal_queue_send_from_isr(hal_queue_t *queue, const void *item);  // never blocks; HAL_ERR_NO_SPACE if full
int hal_queue_receive(hal_queue_t *queue, void *item, uint32_t timeout_ms);

// Short critical section for data shared with interrupts (e.g. 64-bit timestamps on a
// 32-bit CPU). Usable in tasks and interrupts. Keep the protected code to a few lines.
unsigned int hal_critical_enter(void);
void hal_critical_exit(unsigned int key);
