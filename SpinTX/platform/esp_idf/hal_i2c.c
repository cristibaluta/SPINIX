#include "hal_i2c.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "i2cdev.h"
#include "pins.h"

// Raw transfers through esp-idf-lib's i2cdev, which the sensor drivers use too, so the
// bus is shared safely. i2cdev needs one descriptor per chip address.
#define I2C_PORT    0
#define I2C_HZ      400000
#define MAX_DEVICES 4

static i2c_dev_t s_devs[MAX_DEVICES];
static size_t s_count;

static SemaphoreHandle_t lock(void) {
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    static StaticSemaphore_t storage;
    static SemaphoreHandle_t handle;
    taskENTER_CRITICAL(&mux);
    if (handle == NULL) handle = xSemaphoreCreateMutexStatic(&storage);
    taskEXIT_CRITICAL(&mux);
    return handle;
}

// Called with the lock held
static i2c_dev_t *device(uint8_t addr) {
    for (size_t i = 0; i < s_count; i++) {
        if (s_devs[i].addr == addr) return &s_devs[i];
    }
    if (s_count == MAX_DEVICES) return NULL;
    i2c_dev_t *dev = &s_devs[s_count++];
    memset(dev, 0, sizeof(*dev));
    dev->port = I2C_PORT;
    dev->addr = addr;
    dev->cfg.sda_io_num = PIN_I2C_SDA;
    dev->cfg.scl_io_num = PIN_I2C_SCL;
    dev->cfg.master.clk_speed = I2C_HZ;
    return dev;
}

int hal_i2c_write(uint8_t addr, const uint8_t *data, size_t len) {
    SemaphoreHandle_t l = lock();
    xSemaphoreTake(l, portMAX_DELAY);
    i2c_dev_t *dev = device(addr);
    esp_err_t err = dev != NULL ? i2c_dev_write(dev, NULL, 0, data, len) : ESP_ERR_NO_MEM;
    xSemaphoreGive(l);
    return err == ESP_OK ? HAL_OK : HAL_ERR_IO;
}

int hal_i2c_write_read(uint8_t addr, const uint8_t *out, size_t out_len, uint8_t *in, size_t in_len) {
    SemaphoreHandle_t l = lock();
    xSemaphoreTake(l, portMAX_DELAY);
    i2c_dev_t *dev = device(addr);
    esp_err_t err = dev != NULL ? i2c_dev_read(dev, out, out_len, in, in_len) : ESP_ERR_NO_MEM;
    xSemaphoreGive(l);
    return err == ESP_OK ? HAL_OK : HAL_ERR_IO;
}
