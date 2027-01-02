#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/i2c.h>

#include "hal_i2c.h"

// The bus is the `sensor-i2c` devicetree alias of the target overlay. Zephyr I2C
// drivers serialize transfers, so this shares the bus with the sensor drivers.
static const struct device *const bus = DEVICE_DT_GET_OR_NULL(DT_ALIAS(sensor_i2c));

int hal_i2c_write(uint8_t addr, const uint8_t *data, size_t len) {
    if (bus == NULL || !device_is_ready(bus)) return HAL_ERR_NODEV;
    return i2c_write(bus, data, len, addr) == 0 ? HAL_OK : HAL_ERR_IO;
}

int hal_i2c_write_read(uint8_t addr, const uint8_t *out, size_t out_len, uint8_t *in, size_t in_len) {
    if (bus == NULL || !device_is_ready(bus)) return HAL_ERR_NODEV;
    return i2c_write_read(bus, addr, out, out_len, in, in_len) == 0 ? HAL_OK : HAL_ERR_IO;
}
