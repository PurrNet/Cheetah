#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/profile.h"

// What an engine's profiler window shows, worked out once for all of them: the last second or five of what a profile
// measured, or all since the window's Clear, as rows a window writes as they are. The host has one a match, hands it
// each frame that is measured, and asks for a span when its window is drawn (purr_embed_profile_window, where the
// bytes are laid out).
//
// The profile is read four times a second, into the last 16 seconds kept. Its clock and its frames are the match's
// own: they stand still while nothing is measured, so "the last second" is the last one that was, however long ago
// that was. A read in which no tick ran isn't kept: a pause pushes nothing out, and its time isn't the ticks'. A
// profile that starts over (another match) starts this over, and so does a row whose declaration is another's.
#define PURR_PROFILE_WINDOW_EVERY 0.25
#define PURR_PROFILE_WINDOW_KEPT 16.0

// A zeroed one is ready to use.
typedef struct purr_profile_window {
    void *state;
} purr_profile_window;

// A frame of the match begins, `seconds` after the one before: call it for each that is measured, and for no other.
void purr_profile_window_frame(purr_profile_window *w, const purr_profile *p, double seconds);

// Nothing is measured until the next frame said: the time in between is none of the match's.
void purr_profile_window_hold(purr_profile_window *w);

// What is asked for with no seconds starts here.
void purr_profile_window_clear(purr_profile_window *w);

// The last `seconds` that were measured, or all since the clear for 0, `size` bytes that stay until the next call;
// NULL where fewer than two reads are kept to subtract. `p` is the profile the frames were handed.
const uint8_t *purr_profile_window_of(purr_profile_window *w, const purr_profile *p, double seconds, uint32_t *size);

void purr_profile_window_free(purr_profile_window *w);
