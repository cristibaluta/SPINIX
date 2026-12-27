#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * SpinTX -> SpinRX live values, broadcast in BLE advertising (no connection).
 * Pure C, no SDK: used by SpinTX (encode) and SpinRX (decode).
 *
 * One AD structure of type 0xFF (manufacturer specific data):
 *   len (1) | 0xFF (1) | company id 0xFFFF (2, LE) | payload
 * 0xFFFF is the Bluetooth SIG id reserved for tests and unassigned companies; the
 * "SX" magic tells our packets apart from other devices that use it.
 *
 * Payload v1, little-endian (30 bytes, so the AD structure is 34 bytes: more than a
 * legacy advertisement holds, it goes out as BLE 5 extended advertising):
 *   off size
 *    0   2  magic 'S' 'X'
 *    2   1  version (1). A receiver accepts its own version with a longer payload:
 *           new fields are only ever appended.
 *    3   1  sequence, +1 per update (wraps)
 *    4   1  flags, SPINIX_BC_F_*: which groups below are valid
 *    5   2  wheel speed, 0.1 km/h (u16)
 *    7   1  cadence, rpm (u8)
 *    8   2  GPS speed, 0.1 km/h (u16)            GPS
 *   10   2  altitude, m (i16)                      GPS
 *   12   2  temperature, 0.1 C (i16)               ENV
 *   14   1  humidity, % (u8)                       ENV
 *   15   2  pressure, 0.1 hPa (u16)                BARO
 *   17   1  heart rate, bpm (u8)                   HR
 *   18   4  time, unix seconds UTC (u32)           TIME
 *   22   4  distance since SpinTX started, m (u32)
 *   26   2  ascent since SpinTX started, m (u16)
 *   28   2  descent since SpinTX started, m (u16)
 * Position is never broadcast: anyone nearby can read these values.
 */

#define SPINIX_BC_COMPANY_ID   0xFFFF
#define SPINIX_BC_VERSION      1
#define SPINIX_BC_PAYLOAD_LEN  30
#define SPINIX_BC_AD_LEN       (4 + SPINIX_BC_PAYLOAD_LEN)  // what encode writes

#define SPINIX_BC_F_GPS  0x01
#define SPINIX_BC_F_TIME 0x02
#define SPINIX_BC_F_ENV  0x04
#define SPINIX_BC_F_BARO 0x08
#define SPINIX_BC_F_HR   0x10

typedef struct {
    uint8_t seq;
    uint8_t flags;  // SPINIX_BC_F_*; fields of an invalid group are 0
    float wheel_speed_kmh;
    uint8_t cadence_rpm;
    float gps_speed_kmh;
    float altitude_m;
    float temperature_c;
    float humidity_pct;
    float pressure_hpa;
    uint8_t heart_rate;
    uint32_t time_unix_s;
    uint32_t distance_m;
    uint16_t ascent_m;
    uint16_t descent_m;
} spinix_broadcast_t;

// Writes the AD structure (SPINIX_BC_AD_LEN bytes) into `ad`. Values out of range are
// clamped. Returns the length, or 0 if `cap` is too small.
size_t spinix_broadcast_encode(const spinix_broadcast_t *b, uint8_t *ad, size_t cap);

// Looks for a SpinTX AD structure in advertising data (any number of AD structures).
// Returns true and fills `out` (values rounded to the wire resolution) if found.
bool spinix_broadcast_decode(const uint8_t *ad, size_t len, spinix_broadcast_t *out);
