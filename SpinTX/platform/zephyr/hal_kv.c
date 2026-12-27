#include <stdio.h>
#include <zephyr/settings/settings.h>

#include "hal_kv.h"

// Settings subsystem on NVS in the internal `storage_partition`. Every key lives under
// one subtree so it can't clash with keys of other subsystems (e.g. Bluetooth).
#define SUBTREE  "spintx"
#define MAX_NAME (sizeof(SUBTREE "/") + 15)

int hal_kv_init(void) {
    return settings_subsys_init() == 0 ? HAL_OK : HAL_ERR_IO;
}

static int make_name(char *name, const char *key) {
    int n = snprintf(name, MAX_NAME, SUBTREE "/%s", key);
    return (n > 0 && n < (int)MAX_NAME) ? HAL_OK : HAL_ERR_INVALID;
}

typedef struct {
    void *buf;
    size_t len;
    int result;
} load_ctx_t;

static int on_load(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg, void *param) {
    load_ctx_t *ctx = param;
    if (key != NULL) return 0;  // a key below this one, not an exact match

    if (len > ctx->len) {
        ctx->result = HAL_ERR_NO_SPACE;
    } else {
        ssize_t n = read_cb(cb_arg, ctx->buf, len);
        ctx->result = n >= 0 ? (int)n : HAL_ERR_IO;
    }
    return 1;  // stop
}

int hal_kv_load(const char *key, void *buf, size_t len) {
    char name[MAX_NAME];
    if (make_name(name, key) != HAL_OK) return HAL_ERR_INVALID;

    load_ctx_t ctx = {.buf = buf, .len = len, .result = HAL_ERR_NOT_FOUND};
    if (settings_load_subtree_direct(name, on_load, &ctx) != 0) return HAL_ERR_IO;
    return ctx.result;
}

int hal_kv_save(const char *key, const void *data, size_t len) {
    char name[MAX_NAME];
    if (make_name(name, key) != HAL_OK) return HAL_ERR_INVALID;
    return settings_save_one(name, data, len) == 0 ? HAL_OK : HAL_ERR_IO;
}
