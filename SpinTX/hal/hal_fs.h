#pragma once

#include "hal_types.h"

// Files on the data flash. Names are relative to the mount point, e.g. "track.txt".
typedef enum {
    HAL_FS_READ,
    HAL_FS_APPEND,  // create if missing
} hal_fs_mode_t;

// Mounts the filesystem, formatting it if it can't be mounted.
// HAL_ERR_NODEV if the board has no data flash or it doesn't respond.
int hal_fs_init(void);
int hal_fs_open(const char *name, hal_fs_mode_t mode);   // handle >= 0, or negative error
int hal_fs_read(int file, void *buf, size_t len);         // bytes read, 0 at end of file
int hal_fs_write(int file, const void *data, size_t len); // bytes written
// Commits written data to flash: it survives a power loss and other open handles see it.
int hal_fs_sync(int file);
int hal_fs_close(int file);
// Deletes a closed file. HAL_ERR_NOT_FOUND if it doesn't exist.
int hal_fs_remove(const char *name);
int hal_fs_info(uint32_t *total_bytes, uint32_t *used_bytes);
