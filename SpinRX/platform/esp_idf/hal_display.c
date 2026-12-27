#include "hal_display.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal_log.h"
#include "pins.h"

// SSD1681 controller with a 1.54" 200x200 panel (GDEH0154D67 / Waveshare 1.54" V2).
// Own driver instead of espressif/esp_lcd_ssd1681, which can't do partial refresh.

APP_LOG_MODULE(display);

#define SPI_HOST_ID     SPI2_HOST
#define SPI_CLOCK_HZ    (1 * 1000 * 1000)
#define BUSY_TIMEOUT_MS 5000  // a full refresh takes ~2 s

#define CMD_DRIVER_OUTPUT   0x01
#define CMD_DATA_ENTRY      0x11
#define CMD_SW_RESET        0x12
#define CMD_TEMP_SENSOR     0x18
#define CMD_MASTER_ACTIVATE 0x20  // run the sequence chosen with CMD_UPDATE_CTRL2
#define CMD_UPDATE_CTRL2    0x22
#define CMD_WRITE_BW        0x24  // image to show
#define CMD_WRITE_RED       0x26  // on this panel: the image shown, for partial refresh
#define CMD_BORDER          0x3C
#define CMD_RAM_X_RANGE     0x44
#define CMD_RAM_Y_RANGE     0x45
#define CMD_RAM_X_COUNTER   0x4E
#define CMD_RAM_Y_COUNTER   0x4F

// Update sequences: power on, load temperature and waveform, display, power off.
#define SEQ_FULL    0xF7  // display mode 1: redraws every pixel
#define SEQ_PARTIAL 0xFF  // display mode 2: only pixels that differ from CMD_WRITE_RED

static esp_lcd_panel_io_handle_t s_io;

static int cmd(int command, const uint8_t *data, size_t len) {
    return esp_lcd_panel_io_tx_param(s_io, command, data, len) == ESP_OK ? HAL_OK : HAL_ERR_IO;
}

static int wait_idle(void) {
    for (int waited = 0; gpio_get_level(PIN_EPD_BUSY); waited += 10) {
        if (waited >= BUSY_TIMEOUT_MS) return HAL_ERR_TIMEOUT;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return HAL_OK;
}

static int write_ram(int ram_cmd, const uint8_t *frame) {
    int err = cmd(CMD_RAM_X_COUNTER, (uint8_t[]){0}, 1);
    if (!err) err = cmd(CMD_RAM_Y_COUNTER, (uint8_t[]){0, 0}, 2);
    // Queued: the next cmd() waits until it has been sent
    if (!err && esp_lcd_panel_io_tx_color(s_io, ram_cmd, frame, HAL_DISPLAY_FRAME_BYTES) != ESP_OK) {
        err = HAL_ERR_IO;
    }
    return err;
}

static int init_bus(void) {
    const spi_bus_config_t bus = {
        .sclk_io_num = PIN_EPD_CLK,
        .mosi_io_num = PIN_EPD_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = HAL_DISPLAY_FRAME_BYTES,
    };
    if (spi_bus_initialize(SPI_HOST_ID, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return HAL_ERR_IO;

    const esp_lcd_panel_io_spi_config_t io = {
        .dc_gpio_num = PIN_EPD_DC,
        .cs_gpio_num = PIN_EPD_CS,
        .pclk_hz = SPI_CLOCK_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 4,
    };
    if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI_HOST_ID, &io, &s_io) != ESP_OK) {
        return HAL_ERR_IO;
    }

    const gpio_config_t rst = {.pin_bit_mask = 1ULL << PIN_EPD_RST, .mode = GPIO_MODE_OUTPUT};
    const gpio_config_t busy = {
        .pin_bit_mask = 1ULL << PIN_EPD_BUSY,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
    };
    if (gpio_config(&rst) != ESP_OK || gpio_config(&busy) != ESP_OK) return HAL_ERR_IO;
    return HAL_OK;
}

int hal_display_init(void) {
    int err = init_bus();
    if (err) {
        APP_LOGE("SPI init failed");
        return err;
    }

    gpio_set_level(PIN_EPD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_EPD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));

    err = wait_idle();
    if (!err) err = cmd(CMD_SW_RESET, NULL, 0);
    if (!err) err = wait_idle();
    // 200 gate lines (0xC7 + 1), scanning G0 -> G199
    if (!err) err = cmd(CMD_DRIVER_OUTPUT, (uint8_t[]){0xC7, 0x00, 0x00}, 3);
    // RAM address: X (8 pixels per byte) then Y, both incrementing; whole screen
    if (!err) err = cmd(CMD_DATA_ENTRY, (uint8_t[]){0x03}, 1);
    if (!err) err = cmd(CMD_RAM_X_RANGE, (uint8_t[]){0, HAL_DISPLAY_WIDTH / 8 - 1}, 2);
    if (!err) err = cmd(CMD_RAM_Y_RANGE, (uint8_t[]){0, 0, HAL_DISPLAY_HEIGHT - 1, 0}, 4);
    if (!err) err = cmd(CMD_BORDER, (uint8_t[]){0x05}, 1);       // border stays white
    if (!err) err = cmd(CMD_TEMP_SENSOR, (uint8_t[]){0x80}, 1);  // internal sensor
    if (err) {
        APP_LOGE("panel init: %s", hal_err_str(err));
    }
    return err;
}

int hal_display_show(const uint8_t *frame, hal_display_refresh_t refresh) {
    if (s_io == NULL) return HAL_ERR_NODEV;
    if (frame == NULL) return HAL_ERR_INVALID;
    bool full = refresh == HAL_DISPLAY_FULL;

    int err = write_ram(CMD_WRITE_BW, frame);
    if (!err && full) err = write_ram(CMD_WRITE_RED, frame);
    if (!err) err = cmd(CMD_UPDATE_CTRL2, (uint8_t[]){full ? SEQ_FULL : SEQ_PARTIAL}, 1);
    if (!err) err = cmd(CMD_MASTER_ACTIVATE, NULL, 0);
    if (!err) err = wait_idle();
    // The next partial refresh compares against what is shown now
    if (!err && !full) err = write_ram(CMD_WRITE_RED, frame);
    // Returns once the frame has been sent: a command waits for the queued data
    if (!err && !full) err = cmd(CMD_RAM_X_COUNTER, (uint8_t[]){0}, 1);
    if (err) {
        APP_LOGE("refresh: %s", hal_err_str(err));
    }
    return err;
}
