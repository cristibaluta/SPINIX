#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/pm/device.h>
#include <zephyr/sys/poweroff.h>

#include "hal_led.h"
#include "hal_log.h"
#include "hal_power.h"

APP_LOG_MODULE(hal_power);

// 3V3_SW: the external parts' supply, a P-MOSFET switch driven by the `periph_power`
// regulator of the overlay (see docs/schematic.md). The regulator driver switches it
// on at boot without waiting, before the flash and sensor drivers look for their
// chips: give the chips time to start up in between.
#define PERIPH_POWER      DT_NODELABEL(periph_power)
#define PERIPH_STARTUP_US 100000

#if DT_NODE_HAS_STATUS(PERIPH_POWER, okay)
BUILD_ASSERT(CONFIG_REGULATOR_FIXED_INIT_PRIORITY < 76 && CONFIG_SENSOR_INIT_PRIORITY > 76,
             "3V3_SW start-up wait must run between the regulator and the sensor drivers");
#ifdef CONFIG_SPI_NOR
BUILD_ASSERT(CONFIG_SPI_NOR_INIT_PRIORITY > 76, "SPI NOR must start after 3V3_SW");
#endif

static int periph_power_settle(void) {
    k_busy_wait(PERIPH_STARTUP_US);
    return 0;
}
SYS_INIT(periph_power_settle, POST_KERNEL, 76);
#endif

// The LSM6DS3TR-C IMU of the XIAO nRF52840 Sense, driven directly (the Zephyr driver
// is off): wake-up interrupt on INT1, which is also what wakes the nRF from System OFF.
#define IMU DT_NODELABEL(lsm6ds3tr_c)

#if DT_NODE_HAS_STATUS(IMU, okay)
#define HAS_IMU 1

#define REG_WHO_AM_I    0x0F
#define REG_CTRL1_XL    0x10
#define REG_CTRL2_G     0x11
#define REG_CTRL3_C     0x12
#define REG_CTRL6_C     0x15
#define REG_WAKE_UP_SRC 0x1B
#define REG_TAP_CFG     0x58
#define REG_WAKE_UP_THS 0x5B
#define REG_WAKE_UP_DUR 0x5C
#define REG_MD1_CFG     0x5E

#define WHO_AM_I_LSM6DS3TR_C 0x6A
#define WHO_AM_I_LSM6DS3     0x69
#define CTRL3_C_SW_RESET     0x01
#define CTRL1_XL_12HZ5_2G    0x10
#define CTRL6_C_XL_LOW_POWER 0x10
// Interrupts on, slope filter, latched until WAKE_UP_SRC is read
#define TAP_CFG_WAKE_UP      0x91
// 1 LSB = 2 g / 64 = 31 mg
#define WAKE_UP_THRESHOLD    2
#define MD1_CFG_INT1_WU      0x20
#define WAKE_UP_SRC_WU_IA    0x08

static const struct i2c_dt_spec imu = I2C_DT_SPEC_GET(IMU);
static const struct gpio_dt_spec imu_int1 = GPIO_DT_SPEC_GET(IMU, irq_gpios);
static bool imu_ok;

static int imu_write(uint8_t reg, uint8_t value) {
    return i2c_reg_write_byte_dt(&imu, reg, value);
}
#endif

static void log_wake_up(void) {
    uint32_t cause = 0;
    if (hwinfo_get_reset_cause(&cause) != 0) return;
    if (cause & RESET_LOW_POWER_WAKE) APP_LOGI("woke up from deep sleep");
    hwinfo_clear_reset_cause();
}

int hal_power_init(void) {
    log_wake_up();
#ifdef HAS_IMU
    uint8_t id = 0;
    if (!i2c_is_ready_dt(&imu) || i2c_reg_read_byte_dt(&imu, REG_WHO_AM_I, &id) != 0 ||
        (id != WHO_AM_I_LSM6DS3TR_C && id != WHO_AM_I_LSM6DS3)) {
        APP_LOGW("IMU not found (WHO_AM_I 0x%02x)", id);
        return HAL_ERR_NODEV;
    }
    if (!gpio_is_ready_dt(&imu_int1) || gpio_pin_configure_dt(&imu_int1, GPIO_INPUT) != 0) {
        return HAL_ERR_IO;
    }
    if (imu_write(REG_CTRL3_C, CTRL3_C_SW_RESET) != 0) return HAL_ERR_IO;
    k_msleep(10);
    // Accelerometer only, 12.5 Hz low power: a few uA, and it stays on in System OFF
    if (imu_write(REG_CTRL1_XL, CTRL1_XL_12HZ5_2G) != 0 ||
        imu_write(REG_CTRL6_C, CTRL6_C_XL_LOW_POWER) != 0 ||
        imu_write(REG_CTRL2_G, 0) != 0 ||
        imu_write(REG_WAKE_UP_DUR, 0) != 0 ||
        imu_write(REG_WAKE_UP_THS, WAKE_UP_THRESHOLD) != 0 ||
        imu_write(REG_TAP_CFG, TAP_CFG_WAKE_UP) != 0 ||
        imu_write(REG_MD1_CFG, MD1_CFG_INT1_WU) != 0) {
        APP_LOGE("IMU setup failed");
        return HAL_ERR_IO;
    }
    imu_ok = true;
    return HAL_OK;
#else
    return HAL_ERR_NODEV;
#endif
}

bool hal_power_moved(void) {
#ifdef HAS_IMU
    uint8_t src = 0;
    // Reading clears the latched interrupt
    return imu_ok && i2c_reg_read_byte_dt(&imu, REG_WAKE_UP_SRC, &src) == 0 &&
           (src & WAKE_UP_SRC_WU_IA) != 0;
#else
    return false;
#endif
}

// Parks the pins of a bus (pinctrl sleep state) so it doesn't feed the unpowered chips
static void suspend(const struct device *dev) {
    if (dev != NULL && device_is_ready(dev)) {
        (void)pm_device_action_run(dev, PM_DEVICE_ACTION_SUSPEND);
    }
}

void hal_power_off(void) {
    suspend(DEVICE_DT_GET_OR_NULL(DT_ALIAS(gps_uart)));
    suspend(DEVICE_DT_GET_OR_NULL(DT_ALIAS(sensor_i2c)));
#if DT_NODE_HAS_STATUS(DT_NODELABEL(w25q128), okay)
    suspend(DEVICE_DT_GET(DT_BUS(DT_NODELABEL(w25q128))));
    const struct gpio_dt_spec flash_cs = SPI_CS_GPIOS_DT_SPEC_GET(DT_NODELABEL(w25q128));
    (void)gpio_pin_configure_dt(&flash_cs, GPIO_DISCONNECTED);
#endif
#if DT_NODE_HAS_STATUS(PERIPH_POWER, okay)
    (void)regulator_disable(DEVICE_DT_GET(PERIPH_POWER));
#endif

#ifdef HAS_IMU
    (void)hal_power_moved();  // clear the latch: INT1 low until the next movement
    (void)gpio_pin_interrupt_configure_dt(&imu_int1, GPIO_INT_LEVEL_ACTIVE);
#endif

    // Nothing may turn the LED back on in between
    k_sched_lock();
    (void)hal_led_set_rgb(0, 0, 0);
    sys_poweroff();
}
