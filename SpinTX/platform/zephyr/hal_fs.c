#include <errno.h>
#include <stdio.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/kernel.h>
#include <zephyr/storage/flash_map.h>

#include "hal_fs.h"
#include "hal_log.h"

APP_LOG_MODULE(hal_fs);

// LittleFS on the external W25Q128 (`lfs_ext_partition` of the target overlay) when it
// answers, else on the XIAO's own 2 MB QSPI flash (`lfs_partition`). Only one is
// mounted, at the same mount point. File handles are indexes into a small table of
// open files.
#define MOUNT_POINT "/lfs"
#define MAX_FILES   2
#define MAX_PATH    64

typedef struct {
    struct fs_mount_t mount;
    const char *name;
} volume_t;

#if PARTITION_EXISTS(lfs_ext_partition)
FS_LITTLEFS_DECLARE_DEFAULT_CONFIG(lfs_ext_data);
#endif
#if PARTITION_EXISTS(lfs_partition)
FS_LITTLEFS_DECLARE_DEFAULT_CONFIG(lfs_data);
#endif

// In order of preference
static volume_t volumes[] = {
#if PARTITION_EXISTS(lfs_ext_partition)
    {
        .mount = {.type = FS_LITTLEFS, .fs_data = &lfs_ext_data,
                  .storage_dev = (void *)PARTITION_ID(lfs_ext_partition), .mnt_point = MOUNT_POINT},
        .name = "external flash",
    },
#endif
#if PARTITION_EXISTS(lfs_partition)
    {
        .mount = {.type = FS_LITTLEFS, .fs_data = &lfs_data,
                  .storage_dev = (void *)PARTITION_ID(lfs_partition), .mnt_point = MOUNT_POINT},
        .name = "on-board flash",
    },
#endif
};

static struct fs_file_t files[MAX_FILES];
static bool file_used[MAX_FILES];
static K_MUTEX_DEFINE(files_lock);
static bool mounted;

int hal_fs_init(void) {
    if (mounted) return HAL_OK;
    int result = HAL_ERR_NODEV;
    for (size_t i = 0; i < ARRAY_SIZE(volumes); i++) {
        // Formats the partition if it holds no valid LittleFS. A flash chip that
        // doesn't answer gives -ENODEV.
        int err = fs_mount(&volumes[i].mount);
        if (err != 0) {
            APP_LOGW("%s: LittleFS mount failed (%d)", volumes[i].name, err);
            if (err != -ENODEV) result = HAL_ERR_IO;
            continue;
        }
        mounted = true;
        uint32_t total = 0, used = 0;
        if (hal_fs_info(&total, &used) == HAL_OK) {
            APP_LOGI("LittleFS on %s: %u KB total, %u KB used", volumes[i].name, total / 1024,
                     used / 1024);
        }
        return HAL_OK;
    }
    return result;
}

static struct fs_file_t *get_file(int file) {
    if (file < 0 || file >= MAX_FILES || !file_used[file]) return NULL;
    return &files[file];
}

static bool make_path(char path[MAX_PATH], const char *name) {
    int n = snprintf(path, MAX_PATH, MOUNT_POINT "/%s", name);
    return n >= 0 && n < MAX_PATH;
}

int hal_fs_open(const char *name, hal_fs_mode_t mode) {
    char path[MAX_PATH];
    if (!make_path(path, name)) return HAL_ERR_INVALID;

    fs_mode_t flags = mode == HAL_FS_APPEND ? (FS_O_WRITE | FS_O_CREATE | FS_O_APPEND) : FS_O_READ;
    int result = HAL_ERR_NO_SPACE;

    k_mutex_lock(&files_lock, K_FOREVER);
    for (int i = 0; i < MAX_FILES; i++) {
        if (file_used[i]) continue;
        fs_file_t_init(&files[i]);
        int err = fs_open(&files[i], path, flags);
        if (err == 0) {
            file_used[i] = true;
            result = i;
        } else {
            result = err == -ENOENT ? HAL_ERR_NOT_FOUND : HAL_ERR_IO;
        }
        break;
    }
    k_mutex_unlock(&files_lock);
    return result;
}

int hal_fs_read(int file, void *buf, size_t len) {
    struct fs_file_t *f = get_file(file);
    if (f == NULL) return HAL_ERR_INVALID;
    ssize_t n = fs_read(f, buf, len);
    return n >= 0 ? (int)n : HAL_ERR_IO;
}

int hal_fs_write(int file, const void *data, size_t len) {
    struct fs_file_t *f = get_file(file);
    if (f == NULL) return HAL_ERR_INVALID;
    ssize_t n = fs_write(f, data, len);
    if (n == -ENOSPC) return HAL_ERR_NO_SPACE;
    return n >= 0 ? (int)n : HAL_ERR_IO;
}

int hal_fs_sync(int file) {
    struct fs_file_t *f = get_file(file);
    if (f == NULL) return HAL_ERR_INVALID;
    return fs_sync(f) == 0 ? HAL_OK : HAL_ERR_IO;
}

int hal_fs_close(int file) {
    struct fs_file_t *f = get_file(file);
    if (f == NULL) return HAL_ERR_INVALID;
    int err = fs_close(f);
    k_mutex_lock(&files_lock, K_FOREVER);
    file_used[file] = false;
    k_mutex_unlock(&files_lock);
    return err == 0 ? HAL_OK : HAL_ERR_IO;
}

int hal_fs_remove(const char *name) {
    char path[MAX_PATH];
    if (!make_path(path, name)) return HAL_ERR_INVALID;
    int err = fs_unlink(path);
    if (err == -ENOENT) return HAL_ERR_NOT_FOUND;
    return err == 0 ? HAL_OK : HAL_ERR_IO;
}

int hal_fs_info(uint32_t *total_bytes, uint32_t *used_bytes) {
    struct fs_statvfs st;
    if (fs_statvfs(MOUNT_POINT, &st) != 0) return HAL_ERR_IO;
    *total_bytes = st.f_frsize * st.f_blocks;
    *used_bytes = st.f_frsize * (st.f_blocks - st.f_bfree);
    return HAL_OK;
}
