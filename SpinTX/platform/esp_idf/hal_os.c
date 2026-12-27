#include "hal_os.h"

#include "esp_timer.h"

static TickType_t to_ticks(uint32_t ms) {
    if (ms == HAL_WAIT_FOREVER) return portMAX_DELAY;
    TickType_t ticks = pdMS_TO_TICKS(ms);
    return (ms > 0 && ticks == 0) ? 1 : ticks;  // never round a real wait down to zero
}

// All app tasks used priority 5 before the HAL; NimBLE's host task runs well above that.
static UBaseType_t to_freertos_prio(hal_prio_t prio) {
    switch (prio) {
    case HAL_PRIO_HIGH:   return 6;
    case HAL_PRIO_NORMAL: return 5;
    default:              return 4;
    }
}

int hal_task_start(hal_task_t *task, const char *name, hal_task_fn_t fn, void *arg, hal_prio_t prio) {
    if (task == NULL || fn == NULL) return HAL_ERR_INVALID;
    TaskHandle_t handle = xTaskCreateStaticPinnedToCore(fn, name, task->stack_depth, arg,
                                                        to_freertos_prio(prio), task->stack,
                                                        &task->tcb, tskNO_AFFINITY);
    return handle != NULL ? HAL_OK : HAL_ERR_INVALID;
}

void hal_task_exit(void) {
    vTaskDelete(NULL);
}

size_t hal_task_stack_unused(void) {
    return uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t);
}

void hal_sleep_ms(uint32_t ms) {
    vTaskDelay(to_ticks(ms));
}

int64_t HAL_ISR_ATTR hal_now_us(void) {
    return esp_timer_get_time();
}

int hal_mutex_init(hal_mutex_t *mutex) {
    mutex->handle = xSemaphoreCreateMutexStatic(&mutex->buffer);
    return mutex->handle != NULL ? HAL_OK : HAL_ERR_INVALID;
}

int hal_mutex_lock(hal_mutex_t *mutex, uint32_t timeout_ms) {
    return xSemaphoreTake(mutex->handle, to_ticks(timeout_ms)) == pdTRUE ? HAL_OK : HAL_ERR_TIMEOUT;
}

void hal_mutex_unlock(hal_mutex_t *mutex) {
    xSemaphoreGive(mutex->handle);
}

int hal_queue_init(hal_queue_t *queue) {
    queue->handle = xQueueCreateStatic(queue->length, queue->item_size, queue->storage, &queue->buffer);
    return queue->handle != NULL ? HAL_OK : HAL_ERR_INVALID;
}

int hal_queue_send(hal_queue_t *queue, const void *item, uint32_t timeout_ms) {
    if (xQueueSend(queue->handle, item, to_ticks(timeout_ms)) == pdTRUE) return HAL_OK;
    return timeout_ms == 0 ? HAL_ERR_NO_SPACE : HAL_ERR_TIMEOUT;
}

int HAL_ISR_ATTR hal_queue_send_from_isr(hal_queue_t *queue, const void *item) {
    BaseType_t woken = pdFALSE;
    BaseType_t ok = xQueueSendFromISR(queue->handle, item, &woken);
    portYIELD_FROM_ISR(woken);
    return ok == pdTRUE ? HAL_OK : HAL_ERR_NO_SPACE;
}

int hal_queue_receive(hal_queue_t *queue, void *item, uint32_t timeout_ms) {
    return xQueueReceive(queue->handle, item, to_ticks(timeout_ms)) == pdTRUE ? HAL_OK : HAL_ERR_TIMEOUT;
}

// One spinlock for all short ISR/task critical sections. The _SAFE variants work from
// both task and interrupt context.
static portMUX_TYPE s_critical = portMUX_INITIALIZER_UNLOCKED;

unsigned int HAL_ISR_ATTR hal_critical_enter(void) {
    portENTER_CRITICAL_SAFE(&s_critical);
    return 0;
}

void HAL_ISR_ATTR hal_critical_exit(unsigned int key) {
    (void)key;
    portEXIT_CRITICAL_SAFE(&s_critical);
}
