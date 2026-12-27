#pragma once

// Once, before the tasks start.
void display_init(void);
void task_display(void *params);

// Short button press (from the button task): hides the phone notification if one is
// shown, otherwise switches to the next layout.
void display_button_pressed(void);
