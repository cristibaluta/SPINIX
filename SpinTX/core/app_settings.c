#include "app_settings.h"

#include "hal_kv.h"
#include "hal_log.h"

APP_LOG_MODULE(app_settings);

#define KV_KEY                   "settings"
#define SETTINGS_VERSION         1
#define DEFAULT_WHEEL_DIAMETER_M 0.67f  // 700c road bike
#define SETTINGS_MAX_CALLBACKS   5

// Stored as one blob. Bump SETTINGS_VERSION when the layout changes; an older blob is
// then ignored and the defaults are used.
typedef struct {
    uint8_t version;
    float wheel_diameter_m;
} settings_blob_t;

// RAM copy: getters never touch flash.
static settings_blob_t s_settings = {
    .version = SETTINGS_VERSION,
    .wheel_diameter_m = DEFAULT_WHEEL_DIAMETER_M,
};

static app_settings_cb_t s_callbacks[SETTINGS_MAX_CALLBACKS] = {0};
static int s_callback_count = 0;

void app_settings_add_callback(app_settings_cb_t callback) {
    if (s_callback_count < SETTINGS_MAX_CALLBACKS) {
        s_callbacks[s_callback_count++] = callback;
    } else {
        APP_LOGW("max callbacks reached, ignoring");
    }
}

static void notify_callbacks(void) {
    for (int i = 0; i < s_callback_count; i++) {
        if (s_callbacks[i] != NULL) {
            s_callbacks[i]();
        }
    }
}

void app_settings_init(void) {
    int err = hal_kv_init();
    if (err != HAL_OK) {
        APP_LOGE("storage init failed (%s), using defaults", hal_err_str(err));
        return;
    }

    settings_blob_t stored;
    int n = hal_kv_load(KV_KEY, &stored, sizeof(stored));
    if (n == (int)sizeof(stored) && stored.version == SETTINGS_VERSION) {
        s_settings = stored;
        APP_LOGI("loaded: wheel diameter %.2fm", (double)s_settings.wheel_diameter_m);
    } else {
        APP_LOGI("no saved settings (%s), using defaults: wheel diameter %.2fm",
                 n < 0 ? hal_err_str(n) : "old version", (double)s_settings.wheel_diameter_m);
    }
}

float app_settings_get_wheel_diameter(void) {
    return s_settings.wheel_diameter_m;
}

void app_settings_set_wheel_diameter(float diameter) {
    s_settings.wheel_diameter_m = diameter;

    int err = hal_kv_save(KV_KEY, &s_settings, sizeof(s_settings));
    if (err == HAL_OK) {
        APP_LOGI("wheel diameter saved: %.2fm", (double)diameter);
    } else {
        APP_LOGE("save failed (%s); wheel diameter %.2fm kept until reboot",
                 hal_err_str(err), (double)diameter);
    }

    notify_callbacks();
}
