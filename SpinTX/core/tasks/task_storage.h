#pragma once

// Track recording, one CSV line per second:
// lat,lon,alt,gps_speed_kmh,wheel_speed_kmh,cadence,timestamp
// Fixed name for now; one file per ride later.
#define TRACK_FILE "track.csv"

void task_storage(void *param);