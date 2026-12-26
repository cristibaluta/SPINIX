#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/sensor.h>

#include "hal_log.h"
#include "sensors.h"

APP_LOG_MODULE(sensors);

// The target's devicetree overlay names the sensors with aliases. A board without the
// alias gets NULL here, the same as a sensor that is declared but not connected.
static const struct device *const env_dev = DEVICE_DT_GET_OR_NULL(DT_ALIAS(env_sensor));
static const struct device *const baro_dev = DEVICE_DT_GET_OR_NULL(DT_ALIAS(baro_sensor));

static uint32_t present;

// device_is_ready() is false when the driver's init couldn't talk to the chip. Some
// drivers don't touch the bus at init, so a first sample confirms the sensor answers.
static bool probe(const struct device *dev, const char *what)
{
    if (dev == NULL) {
        APP_LOGW("%s: not in devicetree, disabled", what);
        return false;
    }
    if (!device_is_ready(dev) || sensor_sample_fetch(dev) != 0) {
        APP_LOGW("%s (%s): not responding, disabled", what, dev->name);
        return false;
    }
    APP_LOGI("%s (%s): found", what, dev->name);
    return true;
}

uint32_t sensors_init(void)
{
    present = 0;
    if (probe(env_dev, "temperature/humidity")) {
        present |= SENSOR_ENV;
    }
    if (probe(baro_dev, "barometer")) {
        present |= SENSOR_BARO;
    }
    return present;
}

static int read_channel(const struct device *dev, enum sensor_channel chan, float *out)
{
    struct sensor_value v;
    if (sensor_channel_get(dev, chan, &v) != 0) {
        return HAL_ERR_IO;
    }
    *out = sensor_value_to_float(&v);
    return HAL_OK;
}

int sensors_env_read(float *temp_c, float *humidity_pct)
{
    if (!(present & SENSOR_ENV)) {
        return HAL_ERR_NODEV;
    }
    if (sensor_sample_fetch(env_dev) != 0) {
        return HAL_ERR_IO;
    }
    int err = read_channel(env_dev, SENSOR_CHAN_AMBIENT_TEMP, temp_c);
    if (err == HAL_OK) {
        err = read_channel(env_dev, SENSOR_CHAN_HUMIDITY, humidity_pct);
    }
    return err;
}

int sensors_baro_read(float *pressure_hpa)
{
    if (!(present & SENSOR_BARO)) {
        return HAL_ERR_NODEV;
    }
    if (sensor_sample_fetch(baro_dev) != 0) {
        return HAL_ERR_IO;
    }
    float kpa;
    int err = read_channel(baro_dev, SENSOR_CHAN_PRESS, &kpa);
    if (err == HAL_OK) {
        *pressure_hpa = kpa * 10.0f;  // Zephyr reports pressure in kPa
    }
    return err;
}
