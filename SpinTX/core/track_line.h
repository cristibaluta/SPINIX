#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "data.h"

// Track line: one per second, space-separated "<letter><value>" words, like G-code.
// A value that hasn't changed since the previous line (at its written resolution) is
// left out; "<letter>-" means it became unavailable (no GPS fix, sensor missing or
// failing). T is always written.
//
//   T  UTC time, Unix seconds         S  wheel speed, km/h (1 decimal)
//   X  longitude, deg (5 decimals)    C  cadence, rpm
//   Y  latitude, deg (5 decimals)     E  temperature, deg C (1 decimal)
//   Z  altitude, m (1 decimal)        H  humidity, % (integer)
//   V  GPS speed, km/h (1 decimal)    P  pressure, hPa (1 decimal)
//   D  heading, deg from magnetic     B  SpinTX battery, % (integer)
//      north (integer)
//
//   T1798365600 X21.22571 Y45.75372 Z92.4 V18.3 S18.1 C82 E21.4 H48 P1013.2 B87 D274
//   T1798365601 X21.22590 Y45.75380 V18.6 S18.4
//   T1798365602 X- Y- Z- V-
//
// After track_line_reset() the next line has every letter, so a reader can start
// there (first line after boot, first live line after the phone subscribes).

#define TRACK_LINE_FIELDS 12
#define TRACK_LINE_MAX 128  // longest line, '\n' included

typedef struct {
    bool full;  // next line writes every field
    bool present[TRACK_LINE_FIELDS];
    int64_t value[TRACK_LINE_FIELDS];  // at the written resolution
} track_line_t;

void track_line_reset(track_line_t *line);

// Writes the next line of d, '\n' included, to buf and remembers what it wrote.
// Returns its length; 0 if buf is too small. If the line doesn't reach the reader,
// call track_line_reset() so the next one is full.
size_t track_line_encode(track_line_t *line, const bike_data_t *d, char *buf, size_t size);
