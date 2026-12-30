#include "ble_protocol.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WHEEL_MIN_M 0.3f
#define WHEEL_MAX_M 1.5f

// True if data starts with prefix; *rest/*rest_len is what follows it.
static bool starts_with(const uint8_t *data, size_t len, const char *prefix,
                        const char **rest, size_t *rest_len) {
    size_t n = strlen(prefix);
    if (len < n || memcmp(data, prefix, n) != 0) return false;
    *rest = (const char *)data + n;
    *rest_len = len - n;
    return true;
}

static bool parse_float(const char *s, size_t len, float *out) {
    char buf[16];
    if (len == 0 || len >= sizeof(buf)) return false;
    memcpy(buf, s, len);
    buf[len] = '\0';
    char *end;
    *out = strtof(buf, &end);
    return end != buf;
}

ble_cmd_t ble_protocol_parse(const uint8_t *data, size_t len) {
    ble_cmd_t cmd = {.type = BLE_CMD_UNKNOWN};
    const char *rest;
    size_t rest_len;

    if (starts_with(data, len, "GET_GPS", &rest, &rest_len)) {
        cmd.type = BLE_CMD_GET_TRACK;
    } else if (starts_with(data, len, "CLEAR_TRACK", &rest, &rest_len)) {
        cmd.type = BLE_CMD_CLEAR_TRACK;
    } else if (starts_with(data, len, "GET_VERSION", &rest, &rest_len)) {
        cmd.type = BLE_CMD_GET_VERSION;
    } else if (starts_with(data, len, "GET_WHEEL", &rest, &rest_len)) {
        cmd.type = BLE_CMD_GET_WHEEL;
    } else if (starts_with(data, len, "GET_BATTERY", &rest, &rest_len)) {
        cmd.type = BLE_CMD_GET_BATTERY;
    } else if (starts_with(data, len, "SET_WHEEL:", &rest, &rest_len)) {
        float d;
        if (parse_float(rest, rest_len, &d) && d > WHEEL_MIN_M && d < WHEEL_MAX_M) {
            cmd.type = BLE_CMD_SET_WHEEL;
            cmd.wheel_diameter_m = d;
        }
    } else if (starts_with(data, len, "SET_RED", &rest, &rest_len)) {
        cmd.type = BLE_CMD_SET_LED;
        cmd.led_color = LED_COLOR_RED;
    } else if (starts_with(data, len, "SET_GREEN", &rest, &rest_len)) {
        cmd.type = BLE_CMD_SET_LED;
        cmd.led_color = LED_COLOR_GREEN;
    } else if (starts_with(data, len, "SET_BLUE", &rest, &rest_len)) {
        cmd.type = BLE_CMD_SET_LED;
        cmd.led_color = LED_COLOR_BLUE;
    }
    return cmd;
}

size_t ble_protocol_whole_lines(const char *buf, size_t len) {
    while (len > 0 && buf[len - 1] != '\n') len--;
    return len;
}

size_t ble_protocol_wheel_reply(float diameter_m, char *buf, size_t size) {
    // Integer formatting: float printf support is optional on small targets.
    unsigned int scaled = diameter_m > 0 ? (unsigned int)(diameter_m * 10000.0f + 0.5f) : 0;
    int n = snprintf(buf, size, "WHEEL:%u.%04u\n", scaled / 10000, scaled % 10000);
    return n > 0 && (size_t)n < size ? (size_t)n : 0;
}

size_t ble_protocol_battery_reply(const bike_data_t *d, char *buf, size_t size) {
    const char *state = d->battery_state == BATTERY_CHARGING ? "CHARGING"
                        : d->battery_state == BATTERY_FULL   ? "FULL"
                                                             : "DISCHARGING";
    int n = d->battery_valid
                ? snprintf(buf, size, "BATTERY:%u,%s\n", (unsigned)d->battery_percent, state)
                : snprintf(buf, size, "BATTERY:-\n");
    return n > 0 && (size_t)n < size ? (size_t)n : 0;
}
