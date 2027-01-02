#include "hal_uart.h"

#include "board_pins.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"

#define RX_BUFFER_BYTES 2048

int hal_uart_open(hal_uart_t uart, uint32_t baud) {
    if ((unsigned)uart >= HAL_UART_COUNT) return HAL_ERR_INVALID;
    const board_uart_t *b = &board_uarts[uart];
    if (b->rx_gpio < 0) return HAL_ERR_NODEV;

    const uart_config_t cfg = {
        .baud_rate = (int)baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_driver_install(b->port, RX_BUFFER_BYTES, 0, 0, NULL, 0);
    if (err == ESP_OK) err = uart_param_config(b->port, &cfg);
    if (err == ESP_OK) err = uart_set_pin(b->port, b->tx_gpio, b->rx_gpio, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    return err == ESP_OK ? HAL_OK : HAL_ERR_IO;
}

int hal_uart_read(hal_uart_t uart, uint8_t *buf, size_t len, uint32_t timeout_ms) {
    if ((unsigned)uart >= HAL_UART_COUNT || buf == NULL || len == 0) return HAL_ERR_INVALID;
    int port = board_uarts[uart].port;

    // Block for the first byte only, then take whatever else is already buffered.
    TickType_t wait = timeout_ms == HAL_WAIT_FOREVER ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    int n = uart_read_bytes(port, buf, 1, wait);
    if (n <= 0) return n < 0 ? HAL_ERR_IO : 0;

    size_t buffered = 0;
    uart_get_buffered_data_len(port, &buffered);
    if (buffered > len - 1) buffered = len - 1;
    if (buffered > 0) {
        int more = uart_read_bytes(port, buf + 1, buffered, 0);
        if (more > 0) n += more;
    }
    return n;
}

int hal_uart_set_baud(hal_uart_t uart, uint32_t baud) {
    if ((unsigned)uart >= HAL_UART_COUNT) return HAL_ERR_INVALID;
    int port = board_uarts[uart].port;
    if (uart_set_baudrate(port, baud) != ESP_OK) return HAL_ERR_IO;
    uart_flush_input(port);
    return HAL_OK;
}

int hal_uart_write(hal_uart_t uart, const uint8_t *data, size_t len) {
    if ((unsigned)uart >= HAL_UART_COUNT || data == NULL) return HAL_ERR_INVALID;
    const board_uart_t *b = &board_uarts[uart];
    if (b->tx_gpio < 0) return HAL_ERR_NODEV;
    return uart_write_bytes(b->port, data, len) == (int)len ? HAL_OK : HAL_ERR_IO;
}
