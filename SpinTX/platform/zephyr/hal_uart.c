#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/ring_buffer.h>

#include "hal_uart.h"

// Logical UARTs are devicetree aliases in the target overlay. Reception is
// interrupt-driven into a ring buffer; readers sleep on a semaphore until bytes arrive.
#define RX_BUF_SIZE 512

typedef struct {
    const struct device *dev;
    bool open;
    struct ring_buf rx;
    uint8_t rx_storage[RX_BUF_SIZE];
    struct k_sem rx_ready;
    struct k_spinlock lock;
} uart_port_t;

static uart_port_t ports[HAL_UART_COUNT] = {
    [HAL_UART_GPS] = {.dev = DEVICE_DT_GET_OR_NULL(DT_ALIAS(gps_uart))},
};

static void on_irq(const struct device *dev, void *user_data) {
    uart_port_t *port = user_data;

    if (!uart_irq_update(dev)) return;
    while (uart_irq_rx_ready(dev)) {
        uint8_t buf[32];
        int n = uart_fifo_read(dev, buf, sizeof(buf));
        if (n <= 0) break;
        K_SPINLOCK(&port->lock) {
            ring_buf_put(&port->rx, buf, n);  // bytes that don't fit are dropped
        }
        k_sem_give(&port->rx_ready);
    }
}

int hal_uart_open(hal_uart_t uart, uint32_t baud) {
    if ((unsigned)uart >= HAL_UART_COUNT) return HAL_ERR_INVALID;
    uart_port_t *port = &ports[uart];
    if (port->dev == NULL || !device_is_ready(port->dev)) return HAL_ERR_NODEV;
    if (port->open) return HAL_OK;

    struct uart_config cfg;
    if (uart_config_get(port->dev, &cfg) != 0) return HAL_ERR_IO;
    cfg.baudrate = baud;
    if (uart_configure(port->dev, &cfg) != 0) return HAL_ERR_INVALID;

    ring_buf_init(&port->rx, sizeof(port->rx_storage), port->rx_storage);
    k_sem_init(&port->rx_ready, 0, 1);
    if (uart_irq_callback_user_data_set(port->dev, on_irq, port) != 0) return HAL_ERR_NOT_SUPPORTED;
    port->open = true;
    uart_irq_rx_enable(port->dev);
    return HAL_OK;
}

int hal_uart_read(hal_uart_t uart, uint8_t *buf, size_t len, uint32_t timeout_ms) {
    if ((unsigned)uart >= HAL_UART_COUNT || buf == NULL) return HAL_ERR_INVALID;
    uart_port_t *port = &ports[uart];
    if (!port->open) return HAL_ERR_INVALID;

    k_timepoint_t end = sys_timepoint_calc(timeout_ms == HAL_WAIT_FOREVER ? K_FOREVER : K_MSEC(timeout_ms));
    for (;;) {
        uint32_t n = 0;
        K_SPINLOCK(&port->lock) {
            n = ring_buf_get(&port->rx, buf, len);
        }
        if (n > 0) return (int)n;
        if (k_sem_take(&port->rx_ready, sys_timepoint_timeout(end)) != 0) return 0;
    }
}

int hal_uart_set_baud(hal_uart_t uart, uint32_t baud) {
    if ((unsigned)uart >= HAL_UART_COUNT) return HAL_ERR_INVALID;
    uart_port_t *port = &ports[uart];
    if (!port->open) return HAL_ERR_INVALID;

    struct uart_config cfg;
    if (uart_config_get(port->dev, &cfg) != 0) return HAL_ERR_IO;
    cfg.baudrate = baud;
    uart_irq_rx_disable(port->dev);
    int err = uart_configure(port->dev, &cfg);
    K_SPINLOCK(&port->lock) {
        ring_buf_reset(&port->rx);
    }
    uart_irq_rx_enable(port->dev);
    return err == 0 ? HAL_OK : HAL_ERR_INVALID;
}

int hal_uart_write(hal_uart_t uart, const uint8_t *data, size_t len) {
    if ((unsigned)uart >= HAL_UART_COUNT || data == NULL) return HAL_ERR_INVALID;
    uart_port_t *port = &ports[uart];
    if (!port->open) return HAL_ERR_INVALID;

    for (size_t i = 0; i < len; i++) {
        uart_poll_out(port->dev, data[i]);
    }
    return HAL_OK;
}
