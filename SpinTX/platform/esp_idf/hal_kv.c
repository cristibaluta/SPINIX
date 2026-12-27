#include "hal_kv.h"

#include "nvs.h"

#define NVS_NAMESPACE "settings"

int hal_kv_init(void) {
    return HAL_OK;  // NVS is shared with the BLE stack: platform_init() initialises it
}

int hal_kv_load(const char *key, void *buf, size_t len) {
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return HAL_ERR_NOT_FOUND;  // namespace never written
    if (err != ESP_OK) return HAL_ERR_IO;

    size_t size = len;
    err = nvs_get_blob(handle, key, buf, &size);
    nvs_close(handle);

    if (err == ESP_OK) return (int)size;
    if (err == ESP_ERR_NVS_NOT_FOUND) return HAL_ERR_NOT_FOUND;
    if (err == ESP_ERR_NVS_INVALID_LENGTH) return HAL_ERR_NO_SPACE;
    return HAL_ERR_IO;
}

int hal_kv_save(const char *key, const void *data, size_t len) {
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return HAL_ERR_IO;

    esp_err_t err = nvs_set_blob(handle, key, data, len);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);

    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) return HAL_ERR_NO_SPACE;
    return err == ESP_OK ? HAL_OK : HAL_ERR_IO;
}
