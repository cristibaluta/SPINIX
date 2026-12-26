#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>

#include "hal_log.h"
#include "platform.h"

APP_LOG_MODULE(platform);

#define CONSOLE_NODE DT_CHOSEN(zephyr_console)
#define CONSOLE_WAIT_MS 3000

// With the console on USB CDC ACM, anything logged before the host opens the port is
// lost. Wait a little for the terminal (DTR) so boot messages are visible, but never
// block a board that runs without a host.
static void wait_for_usb_console(void)
{
#if DT_NODE_HAS_COMPAT(CONSOLE_NODE, zephyr_cdc_acm_uart) && defined(CONFIG_UART_LINE_CTRL)
    const struct device *console = DEVICE_DT_GET(CONSOLE_NODE);
    if (!device_is_ready(console)) {
        return;
    }
    for (int waited = 0; waited < CONSOLE_WAIT_MS; waited += 100) {
        uint32_t dtr = 0;
        if (uart_line_ctrl_get(console, UART_LINE_CTRL_DTR, &dtr) == 0 && dtr) {
            return;
        }
        k_msleep(100);
    }
#endif
}

void platform_init(void)
{
    wait_for_usb_console();
    APP_LOGI("SpinTX on %s", CONFIG_BOARD_TARGET);
}
