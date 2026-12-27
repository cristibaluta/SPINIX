#pragma once

// Once, before the tasks start.
void display_init(void);
void task_display(void *params);

// Switches to the next layout (from the button task).
void display_next_layout(void);
