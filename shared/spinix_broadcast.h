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
 * 'S' magic and the version tell our packets apart from other devices that use it.
 *
 * Payload v3, little-endian. There are two packets, so that each fits a legacy
 * advertisement (31 bytes), which every phone and scanner app can receive:
 *  - ride: the values that change while riding, on air all the time, updated every second
 *  - status: the values that change slowly, on air for one second every 30 s
 * Both start with:
 *   off size
 *    0   1  magic 'S'
 *    1   1  version (3). A receiver accepts its own version with a longer payload
 *           (extended advertising): new fields are only ever appended.
 *    2   1  type, SPINIX_BC_RIDE or SPINIX_BC_STATUS
 *    3   1  flags, SPINIX_BC_F_*: which groups below are valid
 * Ride (23 bytes):
 *    4   4  time, unix seconds UTC, from GPS (u32)  TIME
 *    8   2  wheel speed, 0.1 km/h (u16)
 *   10   1  cadence, rpm (u8)
 *   11   2  GPS speed, 0.1 km/h (u16)               GPS
 *   13   2  altitude, m (i16)                       GPS
 *   15   1  heart rate, bpm (u8)                    HR
 *   16   3  distance since SpinTX started, m (u24)
 *   19   2  ascent since SpinTX started, m (u16)
 *   21   2  descent since SpinTX started, m (u16)
 * Status (11 bytes):
 *    4   2  temperature, 0.1 C (i16)                ENV
 *    6   1  humidity, % (u8)                        ENV
 *    7   2  pressure, 0.1 hPa (u16)                 BARO
 *    9   1  SpinTX battery level, % (u8)            BATTERY
 *   10   1  SpinTX battery state, SPINIX_BC_BATTERY_*  BATTERY
 * Position is never broadcast: anyone nearby can read these values.
 */

#define SPINIX_BC_COMPANY_ID         0xFFFF
#define SPINIX_BC_VERSION            3
#define SPINIX_BC_RIDE_PAYLOAD_LEN   23
#define SPINIX_BC_STATUS_PAYLOAD_LEN 11
#define SPINIX_BC_DISTANCE_MAX       0xFFFFFFu  // m, larger values are clamped
#define SPINIX_BC_AD_MAX             (4 + SPINIX_BC_RIDE_PAYLOAD_LEN)  // longest encode writes

#define SPINIX_BC_RIDE   0
#define SPINIX_BC_STATUS 1

#define SPINIX_BC_F_GPS     0x01
#define SPINIX_BC_F_TIME    0x02
#define SPINIX_BC_F_ENV     0x04
#define SPINIX_BC_F_BARO    0x08
#define SPINIX_BC_F_HR      0x10
#define SPINIX_BC_F_BATTERY 0x20
#define SPINIX_BC_RIDE_FLAGS   (SPINIX_BC_F_GPS | SPINIX_BC_F_TIME | SPINIX_BC_F_HR)
#define SPINIX_BC_STATUS_FLAGS (SPINIX_BC_F_ENV | SPINIX_BC_F_BARO | SPINIX_BC_F_BATTERY)

#define SPINIX_BC_BATTERY_DISCHARGING 0
#define SPINIX_BC_BATTERY_CHARGING    1
#define SPINIX_BC_BATTERY_FULL        2  // on USB, not charging

typedef struct {
    uint8_t type;   // SPINIX_BC_RIDE or SPINIX_BC_STATUS: encode and decode use its fields
    uint8_t flags;  // SPINIX_BC_F_*; fields of an invalid group are 0
    // ride
    uint32_t time_unix_s;
    float wheel_speed_kmh;
    uint8_t cadence_rpm;
    float gps_speed_kmh;
    float altitude_m;
    uint8_t heart_rate;
    uint32_t distance_m;
    uint16_t ascent_m;
    uint16_t descent_m;
    // status
    float temperature_c;
    float humidity_pct;
    float pressure_hpa;
    uint8_t battery_percent;
    uint8_t battery_state;  // SPINIX_BC_BATTERY_*
} spinix_broadcast_t;

// Writes the AD structure of the packet `b->type` into `ad`. Values out of range are
// clamped. Returns the length, or 0 if `cap` is too small or the type is unknown.
size_t spinix_broadcast_encode(const spinix_broadcast_t *b, uint8_t *ad, size_t cap);

// Looks for a SpinTX AD structure in advertising data (any number of AD structures).
// Returns true and fills `out` (values rounded to the wire resolution, the other
// packet's fields 0) if found.
bool spinix_broadcast_decode(const uint8_t *ad, size_t len, spinix_broadcast_t *out);

// Takes the values and flags of the received packet `packet` into `all`, keeping those
// that came in the other packet.
void spinix_broadcast_merge(spinix_broadcast_t *all, const spinix_broadcast_t *packet);
