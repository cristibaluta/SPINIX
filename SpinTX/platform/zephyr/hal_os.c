#include "hal_os.h"

#include <errno.h>

static k_timeout_t to_timeout(uint32_t ms) {
    if (ms == HAL_WAIT_FOREVER) return K_FOREVER;
    if (ms == 0) return K_NO_WAIT;
    return K_MSEC(ms);
}

// Preemptible priorities: a lower number runs first. Bluetooth host threads are
// cooperative (negative priority), so app tasks never starve the radio.
static int to_zephyr_prio(hal_prio_t prio) {
    switch (prio) {
    case HAL_PRIO_HIGH:   return 5;
    case HAL_PRIO_NORMAL: return 7;
    default:              return 9;
    }
}

static void task_entry(void *p1, void *p2, void *p3) {
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);
    hal_task_t *task = p1;
    task->fn(task->arg);
}

int hal_task_start(hal_task_t *task, const char *name, hal_task_fn_t fn, void *arg, hal_prio_t prio) {
    if (task == NULL || fn == NULL) return HAL_ERR_INVALID;
    task->fn = fn;
    task->arg = arg;
    k_tid_t tid = k_thread_create(&task->thread, task->stack, task->stack_size,
                                  task_entry, task, NULL, NULL,
                                  to_zephyr_prio(prio), 0, K_NO_WAIT);
    k_thread_name_set(tid, name);
    return HAL_OK;
}

void hal_task_exit(void) {
    k_thread_abort(k_current_get());
}

size_t hal_task_stack_unused(void) {
#if defined(CONFIG_INIT_STACKS) && defined(CONFIG_THREAD_STACK_INFO)
    size_t unused = 0;
    if (k_thread_stack_space_get(k_current_get(), &unused) == 0) {
        return unused;
    }
#endif
    return 0;
}

void hal_sleep_ms(uint32_t ms) {
    k_msleep(ms);
}

int64_t hal_now_us(void) {
    return (int64_t)k_ticks_to_us_floor64(k_uptime_ticks());
}

int hal_mutex_init(hal_mutex_t *mutex) {
    return k_mutex_init(mutex) == 0 ? HAL_OK : HAL_ERR_INVALID;
}

int hal_mutex_lock(hal_mutex_t *mutex, uint32_t timeout_ms) {
    return k_mutex_lock(mutex, to_timeout(timeout_ms)) == 0 ? HAL_OK : HAL_ERR_TIMEOUT;
}

void hal_mutex_unlock(hal_mutex_t *mutex) {
    k_mutex_unlock(mutex);
}

int hal_queue_init(hal_queue_t *queue) {
    k_msgq_init(&queue->msgq, queue->buffer, queue->item_size, queue->length);
    return HAL_OK;
}

static int map_msgq_err(int err) {
    if (err == 0) return HAL_OK;
    if (err == -ENOMSG) return HAL_ERR_NO_SPACE;
    return HAL_ERR_TIMEOUT;
}

int hal_queue_send(hal_queue_t *queue, const void *item, uint32_t timeout_ms) {
    return map_msgq_err(k_msgq_put(&queue->msgq, item, to_timeout(timeout_ms)));
}

int hal_queue_send_from_isr(hal_queue_t *queue, const void *item) {
    return map_msgq_err(k_msgq_put(&queue->msgq, item, K_NO_WAIT));
}

int hal_queue_receive(hal_queue_t *queue, void *item, uint32_t timeout_ms) {
    return k_msgq_get(&queue->msgq, item, to_timeout(timeout_ms)) == 0 ? HAL_OK : HAL_ERR_TIMEOUT;
}

unsigned int hal_critical_enter(void) {
    return irq_lock();
}

void hal_critical_exit(unsigned int key) {
    irq_unlock(key);
}
