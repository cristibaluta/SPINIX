// SpinTX BLE protocol, independent of the BLE stack (see hal/hal_ble.h).
//
// Data goes out as notifications, or indications if the phone enabled those instead.
// Every value holds whole text lines in the track line format (see track_line.h).
//
// Live: while the phone is subscribed, one line per second with the current values.
// The first one has every value.
//
// The phone writes text commands to the characteristic:
//   GET_GPS                     recorded track: "BEGIN\n", the track file's lines packed
//                               into each value, then "END\n". Live lines pause meanwhile;
//                               lines received before BEGIN are live lines. The file
//                               starts a full line at every boot.
//   CLEAR_TRACK                 deletes the recorded track; recording goes on in an
//                               empty file. Replies "CLEAR:OK\n" or "CLEAR:FAILED\n"
//   GET_VERSION                 replies "VERSION:<firmware version>\n", e.g. "VERSION:1.0\n"
//   SET_WHEEL:<metres>          wheel diameter, 0.3 .. 1.5; replies like GET_WHEEL
//   GET_WHEEL                   replies "WHEEL:<metres>\n", the stored wheel diameter
//                               (4 decimals, e.g. "WHEEL:0.6700\n")
//   SET_RED, SET_GREEN, SET_BLUE  status LED colour
//   GET_BATTERY                 replies "BATTERY:<percent>,<state>\n", state one of
//                               DISCHARGING, CHARGING, FULL, e.g.
//                               "BATTERY:85,CHARGING\n"; "BATTERY:-\n" without a battery.
//                               The same line is also sent by itself after subscribing
//                               and whenever it changes.
//
// Replies are single lines with a ':' (live lines have none), sent after any track
// transfer in progress.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "data.h"

#define BLE_PROTOCOL_BEGIN "BEGIN\n"
#define BLE_PROTOCOL_END "END\n"
#define BLE_PROTOCOL_CLEAR_OK "CLEAR:OK\n"
#define BLE_PROTOCOL_CLEAR_FAILED "CLEAR:FAILED\n"
#define BLE_PROTOCOL_VERSION_PREFIX "VERSION:"

typedef enum {
    BLE_CMD_UNKNOWN,  // unknown command or invalid argument
    BLE_CMD_GET_TRACK,
    BLE_CMD_CLEAR_TRACK,
    BLE_CMD_GET_VERSION,
    BLE_CMD_GET_WHEEL,
    BLE_CMD_SET_WHEEL,
    BLE_CMD_SET_LED,
    BLE_CMD_GET_BATTERY,
} ble_cmd_type_t;

typedef struct {
    ble_cmd_type_t type;
    float wheel_diameter_m;  // BLE_CMD_SET_WHEEL
    led_color_t led_color;   // BLE_CMD_SET_LED
} ble_cmd_t;

// `data` is not NUL-terminated.
ble_cmd_t ble_protocol_parse(const uint8_t *data, size_t len);

// Length of buf up to and including its last '\n'; 0 if it holds no complete line.
size_t ble_protocol_whole_lines(const char *buf, size_t len);

// Writes the GET_WHEEL reply to buf (NUL-terminated). Returns its length, '\n'
// included; 0 if buf is too small.
size_t ble_protocol_wheel_reply(float diameter_m, char *buf, size_t size);

// Writes the battery line for d's battery values, like ble_protocol_wheel_reply().
size_t ble_protocol_battery_reply(const bike_data_t *d, char *buf, size_t size);
