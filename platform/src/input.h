#pragma once

// What a frame's devices say, as the platform layer (platform.c) is told it: by a run's script (script.h), or by
// the program whose frame the game runs inside (purr/embed.h). There is no window here to read them from.
//
// Positions are in the screen's logical pixels, from its top left, y down.

#include <stdbool.h>
#include <stdint.h>

#include "purr/devices.h"
#include "purr/platform.h"

// Keys, by physical position, in the order purr_keyboard has them.
#define PURR_WINDOW_KEY(name) PURR_KEY_##name,
typedef enum purr_key { PURR_KEYBOARD_KEYS(PURR_WINDOW_KEY) PURR_KEY_COUNT } purr_key;
#undef PURR_WINDOW_KEY

// The mouse. Buttons are bits in purr_mouse's order: left, right, middle,
// back, forward. The wheel is what it turned since the last frame, positive y
// away from the user.
//
// While the cursor is held (`locked`, which only another program's window
// does), `x` and `y` stay where the cursor was when it was locked, and
// `moved_x` and `moved_y` are what the mouse moved since the last frame, y
// down. They're 0 while it isn't locked: the position says how it moved.
typedef struct purr_window_mouse {
    float x, y;
    float wheel_x, wheel_y;
    uint32_t buttons;
    bool locked;
    float moved_x, moved_y;
} purr_window_mouse;

// The first gamepad's buttons, in purr_gamepad's order, the d-pad's after.
#define PURR_WINDOW_PAD(name) PURR_PAD_##name,
#define PURR_WINDOW_DPAD(name) PURR_PAD_dpad_##name,
typedef enum purr_pad_button {
    PURR_GAMEPAD_BUTTONS(PURR_WINDOW_PAD) PURR_DPAD_BUTTONS(PURR_WINDOW_DPAD) PURR_PAD_COUNT
} purr_pad_button;
#undef PURR_WINDOW_PAD
#undef PURR_WINDOW_DPAD

// ...and all it says: sticks from -1 to 1, y down as gamepads report it,
// triggers from 0 to 1, and its buttons as bits (1 << purr_pad_button).
typedef struct purr_window_gamepad {
    bool connected;
    float left_x, left_y, right_x, right_y;
    float left_trigger, right_trigger;
    uint32_t buttons;
} purr_window_gamepad;

// One touch event, as it was reported.
typedef struct purr_touch_report {
    purr_touch_phase phase;
    uint32_t source; // The reporter's number for the finger
    float x, y;
} purr_touch_report;

// A file read ahead on threads of its own (jobs.c), and taken: its bytes (malloc'd, `room` allocated) once read,
// or NULL where none was started, it couldn't be read, or `path` is another file's.
void purr_jobs_read_ahead(const char *path);
uint8_t *purr_jobs_read_ahead_take(const char *path, size_t *size, size_t *room);
