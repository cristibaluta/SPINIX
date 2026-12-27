#include "sensors.h"

#include <aht.h>
#include <dps310.h>

#include "hal_log.h"
#include "pins.h"

APP_LOG_MODULE(sensors);

#define I2C_PORT  0
#define AHT_ADDR  AHT_I2C_ADDRESS_GND  // 0x38
#define DPS_ADDR  DPS310_I2C_ADDRESS_0 // 0x76

static aht_t s_aht;
static dps310_t s_dps;
static uint32_t s_present;

// Needs i2cdev_init() (platform_init). A missing chip fails its init with an I2C error.
static bool probe_aht(void) {
    s_aht.mode = AHT_MODE_NORMAL;
    s_aht.type = AHT_TYPE_AHT20;
    esp_err_t err = aht_init_desc(&s_aht, AHT_ADDR, I2C_PORT, PIN_I2C_SDA, PIN_I2C_SCL);
    if (err != ESP_OK) {
        APP_LOGW("temperature/humidity (AHT20): descriptor init failed (%s), disabled", esp_err_to_name(err));
        return false;
    }
    err = aht_init(&s_aht);
    if (err != ESP_OK) {
        APP_LOGW("temperature/humidity (AHT20 @0x%02x): not responding (%s), disabled",
                 AHT_ADDR, esp_err_to_name(err));
        aht_free_desc(&s_aht);
        return false;
    }
    bool calibrated = false;
    if (aht_get_status(&s_aht, NULL, &calibrated) == ESP_OK && !calibrated) {
        APP_LOGW("temperature/humidity (AHT20): not calibrated");
    }
    APP_LOGI("temperature/humidity (AHT20 @0x%02x): found", AHT_ADDR);
    return true;
}

static bool probe_dps(void) {
    dps310_config_t config = DPS310_CONFIG_DEFAULT();
    esp_err_t err = dps310_init_desc(&s_dps, DPS_ADDR, I2C_PORT, PIN_I2C_SDA, PIN_I2C_SCL);
    if (err != ESP_OK) {
        APP_LOGW("barometer (DPS310): descriptor init failed (%s), disabled", esp_err_to_name(err));
        return false;
    }
    err = dps310_init(&s_dps, &config);
    if (err != ESP_OK) {
        APP_LOGW("barometer (DPS310 @0x%02x): not responding (%s), disabled",
                 DPS_ADDR, esp_err_to_name(err));
        dps310_free_desc(&s_dps);
        return false;
    }
    APP_LOGI("barometer (DPS310 @0x%02x): found", DPS_ADDR);
    return true;
}

uint32_t sensors_init(void) {
    s_present = 0;
    if (probe_aht()) s_present |= SENSOR_ENV;
    if (probe_dps()) s_present |= SENSOR_BARO;
    return s_present;
}

int sensors_env_read(float *temp_c, float *humidity_pct) {
    if (!(s_present & SENSOR_ENV)) return HAL_ERR_NODEV;
    return aht_get_data(&s_aht, temp_c, humidity_pct) == ESP_OK ? HAL_OK : HAL_ERR_IO;
}

int sensors_baro_read(float *pressure_hpa) {
    if (!(s_present & SENSOR_BARO)) return HAL_ERR_NODEV;
    float pa;
    if (dps310_read_pressure(&s_dps, &pa) != ESP_OK) return HAL_ERR_IO;
    *pressure_hpa = pa / 100.0f;  // driver reports pascals
    return HAL_OK;
}
