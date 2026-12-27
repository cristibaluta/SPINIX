// SpinTX BLE protocol, independent of the BLE stack (see hal/hal_ble.h).
//
// The phone writes text commands to the characteristic:
//   GET_GPS                     recorded track: CSV lines (see task_storage.h), whole lines
//                               packed into each indication, then "END\n"
//   SET_WHEEL:<metres>          wheel diameter, 0.3 .. 1.5
//   SET_RED, SET_GREEN, SET_BLUE  status LED colour

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "data.h"

#define BLE_PROTOCOL_END "END\n"

typedef enum {
    BLE_CMD_UNKNOWN,  // unknown command or invalid argument
    BLE_CMD_GET_TRACK,
    BLE_CMD_SET_WHEEL,
    BLE_CMD_SET_LED,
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
