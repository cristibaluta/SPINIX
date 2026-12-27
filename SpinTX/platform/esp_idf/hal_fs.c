#include "hal_fs.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#include "driver/spi_master.h"
#include "esp_flash.h"
#include "esp_flash_spi_init.h"
#include "esp_littlefs.h"
#include "esp_partition.h"
#include "hal_log.h"
#include "pins.h"

APP_LOG_MODULE(hal_fs);

#define MOUNT_POINT     "/littlefs"
#define PARTITION_LABEL "spin-tx"
#define MAX_PATH        64

// LittleFS on an external SPI flash chip, mounted through the VFS, so file handles are
// plain VFS file descriptors.
int hal_fs_init(void) {
    const esp_flash_spi_device_config_t device_config = {
        .host_id = SPI2_HOST,
        .cs_id = 0,
        .cs_io_num = PIN_FLASH_CS,
        .io_mode = SPI_FLASH_DIO,
        .freq_mhz = 40,
    };

    // TODO: the SPI2 bus is never initialized (spi_bus_initialize) and pins.h has no
    // MISO pin, so this fails until the flash wiring is defined. Storage is then disabled.
    esp_flash_t *ext_flash = NULL;
    esp_err_t err = spi_bus_add_flash_device(&ext_flash, &device_config);
    if (err != ESP_OK) {
        APP_LOGE("spi_bus_add_flash_device failed: %s", esp_err_to_name(err));
        return HAL_ERR_NODEV;
    }
    err = esp_flash_init(ext_flash);
    if (err != ESP_OK) {
        APP_LOGE("esp_flash_init failed: %s", esp_err_to_name(err));
        spi_bus_remove_flash_device(ext_flash);
        return HAL_ERR_NODEV;
    }

    uint32_t flash_size = 0;
    err = esp_flash_get_size(ext_flash, &flash_size);
    if (err != ESP_OK || flash_size == 0) {
        APP_LOGE("esp_flash_get_size failed: %s", esp_err_to_name(err));
        spi_bus_remove_flash_device(ext_flash);
        return HAL_ERR_NODEV;
    }

    err = esp_partition_register_external(ext_flash, 0, flash_size, PARTITION_LABEL,
                                          ESP_PARTITION_TYPE_DATA,
                                          ESP_PARTITION_SUBTYPE_DATA_SPIFFS, NULL);
    if (err != ESP_OK) {
        APP_LOGE("esp_partition_register_external failed: %s", esp_err_to_name(err));
        spi_bus_remove_flash_device(ext_flash);
        return HAL_ERR_IO;
    }

    const esp_vfs_littlefs_conf_t conf = {
        .base_path = MOUNT_POINT,
        .partition_label = PARTITION_LABEL,
        .format_if_mount_failed = true,
        .dont_mount = false,
    };
    err = esp_vfs_littlefs_register(&conf);
    if (err != ESP_OK) {
        APP_LOGE("LittleFS mount failed: %s", esp_err_to_name(err));
        return HAL_ERR_IO;
    }

    uint32_t total = 0, used = 0;
    if (hal_fs_info(&total, &used) == HAL_OK) {
        APP_LOGI("LittleFS mounted: %lu KB total, %lu KB used",
                 (unsigned long)(total / 1024), (unsigned long)(used / 1024));
    }
    return HAL_OK;
}

static bool make_path(char path[MAX_PATH], const char *name) {
    int n = snprintf(path, MAX_PATH, MOUNT_POINT "/%s", name);
    return n >= 0 && n < MAX_PATH;
}

int hal_fs_open(const char *name, hal_fs_mode_t mode) {
    char path[MAX_PATH];
    if (!make_path(path, name)) return HAL_ERR_INVALID;

    int flags = mode == HAL_FS_APPEND ? (O_WRONLY | O_CREAT | O_APPEND) : O_RDONLY;
    int fd = open(path, flags, 0644);
    if (fd >= 0) return fd;
    return mode == HAL_FS_READ ? HAL_ERR_NOT_FOUND : HAL_ERR_IO;
}

int hal_fs_read(int file, void *buf, size_t len) {
    ssize_t n = read(file, buf, len);
    return n >= 0 ? (int)n : HAL_ERR_IO;
}

int hal_fs_write(int file, const void *data, size_t len) {
    ssize_t n = write(file, data, len);
    return n >= 0 ? (int)n : HAL_ERR_IO;
}

int hal_fs_sync(int file) {
    return fsync(file) == 0 ? HAL_OK : HAL_ERR_IO;
}

int hal_fs_close(int file) {
    return close(file) == 0 ? HAL_OK : HAL_ERR_IO;
}

int hal_fs_remove(const char *name) {
    char path[MAX_PATH];
    if (!make_path(path, name)) return HAL_ERR_INVALID;
    if (unlink(path) == 0) return HAL_OK;
    return errno == ENOENT ? HAL_ERR_NOT_FOUND : HAL_ERR_IO;
}

int hal_fs_info(uint32_t *total_bytes, uint32_t *used_bytes) {
    size_t total = 0, used = 0;
    if (esp_littlefs_info(PARTITION_LABEL, &total, &used) != ESP_OK) return HAL_ERR_IO;
    *total_bytes = (uint32_t)total;
    *used_bytes = (uint32_t)used;
    return HAL_OK;
}
