#pragma once

#include "hal_types.h"

// Small persistent values (settings). Keys are at most 15 characters.
int hal_kv_init(void);
// Returns bytes read, or HAL_ERR_NOT_FOUND if the key was never saved.
int hal_kv_load(const char *key, void *buf, size_t len);
int hal_kv_save(const char *key, const void *data, size_t len);
