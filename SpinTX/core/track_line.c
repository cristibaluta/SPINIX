#include "track_line.h"

#include <string.h>

enum { F_T, F_X, F_Y, F_Z, F_V, F_S, F_C, F_E, F_H, F_P, F_B, F_D };

static const struct {
    char letter;
    uint8_t decimals;
} fields[TRACK_LINE_FIELDS] = {
    [F_T] = {'T', 0}, [F_X] = {'X', 5}, [F_Y] = {'Y', 5}, [F_Z] = {'Z', 1}, [F_V] = {'V', 1},
    [F_S] = {'S', 1}, [F_C] = {'C', 0}, [F_E] = {'E', 1}, [F_H] = {'H', 0}, [F_P] = {'P', 1},
    [F_B] = {'B', 0}, [F_D] = {'D', 0},
};

typedef struct {
    char *buf;
    size_t size;
    size_t len;
    bool overflow;
} out_t;

// value * 10^decimals, rounded half away from zero
static int64_t scaled(double value, uint8_t decimals) {
    for (uint8_t i = 0; i < decimals; i++) value *= 10.0;
    return value >= 0 ? (int64_t)(value + 0.5) : -(int64_t)(-value + 0.5);
}

static void put_char(out_t *o, char c) {
    if (o->len < o->size) {
        o->buf[o->len++] = c;
    } else {
        o->overflow = true;
    }
}

// value / 10^decimals in fixed point, e.g. (-5, 1) -> "-0.5"
static void put_fixed(out_t *o, int64_t value, uint8_t decimals) {
    char digits[24];
    int n = 0;
    uint64_t u = value < 0 ? (uint64_t)(-(value + 1)) + 1 : (uint64_t)value;
    do {
        digits[n++] = (char)('0' + u % 10);
        u /= 10;
    } while (u > 0 || n <= decimals);
    if (value < 0) put_char(o, '-');
    while (n > 0) {
        if (n == decimals) put_char(o, '.');
        put_char(o, digits[--n]);
    }
}

void track_line_reset(track_line_t *line) {
    memset(line, 0, sizeof(*line));
    line->full = true;
}

size_t track_line_encode(track_line_t *line, const bike_data_t *d, char *buf, size_t size) {
    bool present[TRACK_LINE_FIELDS];
    int64_t value[TRACK_LINE_FIELDS];

    present[F_T] = d->time_valid;
    value[F_T] = d->time_unix_s;
    present[F_X] = present[F_Y] = present[F_Z] = present[F_V] = d->gps_valid;
    value[F_X] = scaled(d->lon_deg, fields[F_X].decimals);
    value[F_Y] = scaled(d->lat_deg, fields[F_Y].decimals);
    value[F_Z] = scaled(d->altitude_m, fields[F_Z].decimals);
    value[F_V] = scaled(d->gps_speed_kmh, fields[F_V].decimals);
    present[F_S] = present[F_C] = true;
    value[F_S] = scaled(d->wheel_speed_kmh, fields[F_S].decimals);
    value[F_C] = d->cadence_rpm;
    present[F_E] = present[F_H] = d->env_valid;
    value[F_E] = scaled(d->temperature_c, fields[F_E].decimals);
    value[F_H] = scaled(d->humidity_pct, fields[F_H].decimals);
    present[F_P] = d->baro_valid;
    value[F_P] = scaled(d->pressure_hpa, fields[F_P].decimals);
    present[F_B] = d->battery_valid;
    value[F_B] = d->battery_percent;
    present[F_D] = d->heading_valid;
    value[F_D] = d->heading_deg;

    out_t o = {.buf = buf, .size = size};
    for (int i = 0; i < TRACK_LINE_FIELDS; i++) {
        bool changed = present[i] != line->present[i] || (present[i] && value[i] != line->value[i]);
        if (i != F_T && !line->full && !changed) continue;
        if (o.len > 0) put_char(&o, ' ');
        put_char(&o, fields[i].letter);
        if (present[i]) {
            put_fixed(&o, value[i], fields[i].decimals);
        } else {
            put_char(&o, '-');
        }
    }
    put_char(&o, '\n');
    if (o.overflow) return 0;

    line->full = false;
    memcpy(line->present, present, sizeof(present));
    memcpy(line->value, value, sizeof(value));
    return o.len;
}
