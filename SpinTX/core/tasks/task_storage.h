#pragma once

// Track recording, one line per second in the format of track_line.h.
// Fixed name for now; one file per ride later.
#define TRACK_FILE "track.txt"

// Call once before the tasks start.
void storage_init(void);

// Deletes the recorded track; recording goes on in a new, empty file. Any task.
// HAL_ERR_NODEV when recording is off (no data flash).
int storage_clear_track(void);

// Closes the track file, keeping what was written, and stops recording. Before power off.
void storage_stop(void);

void task_storage(void *param);
