#include "task_rgb_led.h"

#include "data.h"
#include "hal_led.h"
#include "hal_log.h"
#include "hal_os.h"
#include "sensor_status.h"

APP_LOG_MODULE(rgb_led);

// Startup sensor check: blink red once per sensor that failed, then stay
// green (all found), orange (some failed) or red (all failed).
#define CHECK_TIMEOUT_MS 8000  // GPS reports after trying every baud rate (6 s)
#define CHECK_POLL_MS    100
#define BLINK_ON_MS      300
#define BLINK_OFF_MS     300
#define BLINK_PAUSE_MS   700  // after the blinks, before the steady colour
#define POLL_MS          100

volatile led_color_t g_led_color = LED_COLOR_NONE;
static volatile bool s_phone_connected;

void rgb_led_phone_connected(bool connected) {
    s_phone_connected = connected;
}

static void set_color(led_color_t color) {
    switch (color) {
        case LED_COLOR_RED:
            hal_led_set_rgb(255, 0, 0);
            break;
        case LED_COLOR_GREEN:
            hal_led_set_rgb(0, 255, 0);
            break;
        case LED_COLOR_BLUE:
            hal_led_set_rgb(0, 0, 255);
            break;
        case LED_COLOR_ORANGE:
            hal_led_set_rgb(255, 128, 0);  // red + green on the XIAO's on/off LEDs
            break;
        case LED_COLOR_PURPLE:
            hal_led_set_rgb(128, 0, 255);  // red + blue on the XIAO's on/off LEDs
            break;
        case LED_COLOR_NONE:
            hal_led_set_rgb(0, 0, 0);
            break;
    }
}

static led_color_t show_sensor_check(void) {
    unsigned ok, failed;
    for (int waited_ms = 0; !sensor_status_counts(&ok, &failed) && waited_ms < CHECK_TIMEOUT_MS;
         waited_ms += CHECK_POLL_MS) {
        hal_sleep_ms(CHECK_POLL_MS);
    }
    for (int i = 0; i < SENSOR_STATUS_COUNT; i++) {
        if (!sensor_status_reported(i)) {
            APP_LOGW("%s: no result in %d s, counted as failed", sensor_status_name(i),
                     CHECK_TIMEOUT_MS / 1000);
        }
    }
    failed = SENSOR_STATUS_COUNT - ok;
    APP_LOGI("sensors: %u ok, %u failed", ok, failed);

    for (unsigned i = 0; i < failed; i++) {
        set_color(LED_COLOR_RED);
        hal_sleep_ms(BLINK_ON_MS);
        set_color(LED_COLOR_NONE);
        hal_sleep_ms(BLINK_OFF_MS);
    }
    if (failed > 0) hal_sleep_ms(BLINK_PAUSE_MS);

    return failed == 0 ? LED_COLOR_GREEN : ok == 0 ? LED_COLOR_RED : LED_COLOR_ORANGE;
}

void task_rgb_led(void *params) {
    int err = hal_led_init();
    if (err != HAL_OK) {
        APP_LOGW("no status LED (%s), task exiting", hal_err_str(err));
        hal_task_exit();
        return;
    }

    led_color_t current_color = show_sensor_check();
    set_color(current_color);
    if (g_led_color == LED_COLOR_NONE) g_led_color = current_color;  // unless set over BLE meanwhile

    // Purple while a phone is connected; the phone can still change it (set LED command).
    // When it leaves, the colour from before it connected comes back.
    bool phone = false;
    led_color_t before_phone = LED_COLOR_NONE;
    while (1) {
        if (s_phone_connected != phone) {
            phone = s_phone_connected;
            if (phone) {
                before_phone = g_led_color;
                g_led_color = LED_COLOR_PURPLE;
            } else {
                g_led_color = before_phone;
            }
        }
        if (g_led_color != current_color) {
            current_color = g_led_color;
            set_color(current_color);
        }
        hal_sleep_ms(POLL_MS);
    }
}
