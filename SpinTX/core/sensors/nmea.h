// NMEA 0183 decoder for GPS receivers. Pure C: bytes in, fixes out. The caller owns
// the serial port (see task_gps.c).

#pragma once

#include <stdbool.h>
#include <stdint.h>

#define NMEA_MAX_LINE 96  // NMEA allows 82 characters per sentence

typedef struct {
    double lat_deg;     // + north
    double lon_deg;     // + east
    float altitude_m;   // above mean sea level
    float speed_kmh;
    float course_deg;
    uint8_t sats_in_use;
    uint8_t quality;    // GGA fix quality: 0 = none, 1 = GPS, 2 = DGPS, ...
    bool valid;         // RMC status 'A'
    uint8_t hour, minute, second;  // UTC
    uint8_t day, month;
    uint16_t year;      // 0 until RMC has a date
} gps_fix_t;

typedef enum {
    NMEA_NONE,  // mid-sentence, or a line that was dropped (bad checksum, too long)
    NMEA_LINE,  // a sentence passed its checksum
    NMEA_FIX,   // like NMEA_LINE, and GGA + RMC of a new fix are complete: *fix is filled
} nmea_result_t;

typedef struct {
    char line[NMEA_MAX_LINE];
    uint8_t len;
    bool overflow;
    uint8_t seen;   // sentences of the current fix received so far
    gps_fix_t fix;  // fix being assembled
} nmea_decoder_t;

void nmea_decoder_init(nmea_decoder_t *dec);
nmea_result_t nmea_decoder_feed(nmea_decoder_t *dec, char c, gps_fix_t *fix);

// UTC date and time of the fix as Unix seconds; -1 if the receiver has no date yet.
// Receivers usually know the time before they have a position fix.
int64_t nmea_fix_unix_time(const gps_fix_t *fix);
