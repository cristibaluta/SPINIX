#include "nmea.h"

#include <stdlib.h>
#include <string.h>

#define MAX_FIELDS 20
#define KNOTS_TO_KMH 1.852f

enum {
    SEEN_GGA = 1u << 0,
    SEEN_RMC = 1u << 1,
    SEEN_ALL = SEEN_GGA | SEEN_RMC,
};

void nmea_decoder_init(nmea_decoder_t *dec) {
    memset(dec, 0, sizeof(*dec));
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// "$....*HH": XOR of everything between '$' and '*' must equal HH.
static bool checksum_ok(const char *line, uint8_t len) {
    if (len < 4 || line[0] != '$') return false;
    const char *star = memchr(line, '*', len);
    if (star == NULL || star + 3 > line + len) return false;

    uint8_t sum = 0;
    for (const char *p = line + 1; p < star; p++) sum ^= (uint8_t)*p;

    int hi = hex_value(star[1]);
    int lo = hex_value(star[2]);
    return hi >= 0 && lo >= 0 && sum == (uint8_t)((hi << 4) | lo);
}

static uint8_t two_digits(const char *s) {
    return (uint8_t)((s[0] - '0') * 10 + (s[1] - '0'));
}

static bool all_digits(const char *s, int n) {
    for (int i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

// "ddmm.mmmm" / "dddmm.mmmm" + hemisphere -> signed degrees. Double: a float loses
// the 5th decimal of a degree (~1 m).
static double parse_coord(const char *value, const char *hemisphere) {
    double raw = strtod(value, NULL);
    int deg = (int)(raw / 100.0);
    double result = deg + (raw - deg * 100.0) / 60.0;
    return (hemisphere[0] == 'S' || hemisphere[0] == 'W') ? -result : result;
}

static void parse_time(nmea_decoder_t *dec, const char *s) {
    if (strlen(s) >= 6 && all_digits(s, 6)) {
        dec->fix.hour = two_digits(s);
        dec->fix.minute = two_digits(s + 2);
        dec->fix.second = two_digits(s + 4);
    }
}

// $xxGGA,time,lat,N,lon,E,quality,sats,hdop,alt,M,geoid,M,...
static void parse_gga(nmea_decoder_t *dec, char **f, int n) {
    if (n < 10) return;
    parse_time(dec, f[1]);
    dec->fix.lat_deg = parse_coord(f[2], f[3]);
    dec->fix.lon_deg = parse_coord(f[4], f[5]);
    dec->fix.quality = (uint8_t)strtol(f[6], NULL, 10);
    dec->fix.sats_in_use = (uint8_t)strtol(f[7], NULL, 10);
    dec->fix.altitude_m = strtof(f[9], NULL);
}

// $xxRMC,time,status,lat,N,lon,E,speed_knots,course,ddmmyy,...
static void parse_rmc(nmea_decoder_t *dec, char **f, int n) {
    if (n < 10) return;
    parse_time(dec, f[1]);
    dec->fix.valid = f[2][0] == 'A';
    dec->fix.lat_deg = parse_coord(f[3], f[4]);
    dec->fix.lon_deg = parse_coord(f[5], f[6]);
    dec->fix.speed_kmh = strtof(f[7], NULL) * KNOTS_TO_KMH;
    dec->fix.course_deg = strtof(f[8], NULL);
    if (strlen(f[9]) >= 6 && all_digits(f[9], 6)) {
        dec->fix.day = two_digits(f[9]);
        dec->fix.month = two_digits(f[9] + 2);
        dec->fix.year = 2000 + two_digits(f[9] + 4);
    }
}

// Splits the checked line in place at ',' (and ends it at '*'); returns the field count.
static int split_fields(char *line, char **fields) {
    *strchr(line, '*') = '\0';
    int n = 0;
    char *p = line;
    while (n < MAX_FIELDS) {
        fields[n++] = p;
        p = strchr(p, ',');
        if (p == NULL) break;
        *p++ = '\0';
    }
    return n;
}

static nmea_result_t handle_line(nmea_decoder_t *dec, gps_fix_t *fix) {
    if (!checksum_ok(dec->line, dec->len)) return NMEA_NONE;

    char *f[MAX_FIELDS];
    int n = split_fields(dec->line, f);

    // f[0] is "$" + 2-letter talker (GP, GN, GL, ...) + sentence type.
    const char *type = strlen(f[0]) == 6 ? f[0] + 3 : "";
    if (strcmp(type, "GGA") == 0) {
        parse_gga(dec, f, n);
        dec->seen |= SEEN_GGA;
    } else if (strcmp(type, "RMC") == 0) {
        parse_rmc(dec, f, n);
        dec->seen |= SEEN_RMC;
    }

    if (dec->seen == SEEN_ALL) {
        dec->seen = 0;
        *fix = dec->fix;
        return NMEA_FIX;
    }
    return NMEA_LINE;
}

nmea_result_t nmea_decoder_feed(nmea_decoder_t *dec, char c, gps_fix_t *fix) {
    if (c == '$') {  // start of sentence: drop any partial line
        dec->line[0] = c;
        dec->len = 1;
        dec->overflow = false;
        return NMEA_NONE;
    }
    if (dec->len == 0) return NMEA_NONE;  // waiting for '$'

    if (c == '\r' || c == '\n') {
        nmea_result_t result = NMEA_NONE;
        if (!dec->overflow) {
            dec->line[dec->len] = '\0';
            result = handle_line(dec, fix);
        }
        dec->len = 0;
        return result;
    }

    if (dec->len < NMEA_MAX_LINE - 1) {
        dec->line[dec->len++] = c;
    } else {
        dec->overflow = true;
    }
    return NMEA_NONE;
}

// Days since 1970-01-01 of a proleptic Gregorian date (Howard Hinnant's days_from_civil).
static int64_t days_from_civil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

int64_t nmea_fix_unix_time(const gps_fix_t *fix) {
    if (fix->year == 0 || fix->month < 1 || fix->month > 12 || fix->day < 1 || fix->day > 31 ||
        fix->hour > 23 || fix->minute > 59 || fix->second > 60) {
        return -1;
    }
    return days_from_civil(fix->year, fix->month, fix->day) * 86400 +
           fix->hour * 3600 + fix->minute * 60 + fix->second;
}
