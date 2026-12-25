#pragma once

// The platform layer inside another program's frame (purr/embed.h, embed.c):
// what that program's window read stands in for a run's script.

#include "purr/embed.h"

// The frame's input and screen, before purr_platform_poll: until the next
// call, the devices and the screen are these. NULL `input` is a frame with
// nothing held.
void purr_platform_embed_frame(const purr_embed_input *input, purr_float2 screen_size);

// Another relay than PURR_RELAY's or the default, or NULL for those again (rooms.c).
void purr_platform_set_relay(const char *url);
// The project rooms on PurrLay belong to, or NULL for $PURR_PROJECT_KEY or none (rooms.c).
void purr_platform_set_project_key(const char *key);

// The next frame on a page is timed from now: the program takes over one that ran until then (platform.c).
void purr_platform_begin_again(void);

// The dev console binds the schema on demand. Drop it with the JSON it describes, including on hot reload.
extern void (*purr_console_reset)(bool closing);
bool purr_console_hash(purr_embed *e, uint64_t *hash);
