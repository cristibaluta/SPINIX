#include "platform.h"

#include "driver/gpio.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "hal_log.h"
#include "i2cdev.h"
#include "nvs_flash.h"

APP_LOG_MODULE(platform);

void platform_init(void) {
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t flash_size = 0;
    esp_flash_get_size(NULL, &flash_size);
    APP_LOGI("SpinTX on %s rev %d, %d core(s), %lu MB flash", CONFIG_IDF_TARGET,
             chip.revision, chip.cores, (unsigned long)(flash_size >> 20));

    // NVS: settings (hal_kv) and the BLE stack (PHY calibration).
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        // Partition was truncated or written by a newer NVS format: start over.
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        APP_LOGE("NVS init: %s", esp_err_to_name(err));
    }

    // Once, shared by every GPIO interrupt (hal_gpio_irq_enable).
    err = gpio_install_isr_service(0);
    if (err != ESP_OK) {
        APP_LOGE("GPIO ISR service: %s", esp_err_to_name(err));
    }

    // Shared I2C bus for the esp-idf-lib sensor drivers.
    err = i2cdev_init();
    if (err != ESP_OK) {
        APP_LOGE("i2cdev init: %s", esp_err_to_name(err));
    }
}
