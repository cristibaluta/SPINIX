#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/sensor.h>
#ifdef CONFIG_SOC_FAMILY_NORDIC_NRF
#include <hal/nrf_power.h>
#endif

#include "hal_battery.h"

// From the target overlay: a "voltage-divider" node on the battery and, optionally,
// the charger's status pin (active while charging).
static const struct device *const vbatt = DEVICE_DT_GET_OR_NULL(DT_ALIAS(battery_sensor));
static const struct gpio_dt_spec charge = GPIO_DT_SPEC_GET_OR(DT_ALIAS(charge_status), gpios, {0});

static bool usb_powered(void)
{
#if defined(CONFIG_SOC_FAMILY_NORDIC_NRF) && NRF_POWER_HAS_USBREG
    return nrf_power_usbregstatus_vbusdet_get(NRF_POWER);
#else
    return false;
#endif
}

int hal_battery_init(void)
{
    if (vbatt == NULL || !device_is_ready(vbatt)) {
        return HAL_ERR_NODEV;
    }
    if (charge.port != NULL &&
        (!gpio_is_ready_dt(&charge) || gpio_pin_configure_dt(&charge, GPIO_INPUT) != 0)) {
        return HAL_ERR_IO;
    }
    return HAL_OK;
}

int hal_battery_read(hal_battery_reading_t *out)
{
    struct sensor_value v;
    if (sensor_sample_fetch(vbatt) != 0 ||
        sensor_channel_get(vbatt, SENSOR_CHAN_VOLTAGE, &v) != 0) {
        return HAL_ERR_IO;
    }
    int64_t mv = sensor_value_to_milli(&v);
    out->millivolts = (uint16_t)CLAMP(mv, 0, UINT16_MAX);
    out->external_power = usb_powered();
    out->charging = charge.port != NULL && gpio_pin_get_dt(&charge) == 1;
    return HAL_OK;
}
