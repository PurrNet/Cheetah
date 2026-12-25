#pragma once

// A run's devices (purr_platform_open_headless): what they say is made up,
// never the system's, so nothing on this machine's desk gets into a run.
// Events come one at a time (purr_platform_input) or from a script, a file of
// them by frame, which also says when the run ends (see script.c for what a
// line is).
//
// platform.c polls these, in input.h's terms, as it reads what another
// program's window read (purr/embed.h).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "input.h"

bool purr_script_key_held(purr_key key);
void purr_script_mouse_state(purr_window_mouse *out);
void purr_script_gamepad_state(purr_window_gamepad *out);
bool purr_script_touchscreen(void);
bool purr_script_take_touch(purr_touch_report *report);
uint32_t purr_script_take_char(void);

// One event into the devices, as a script's line has it after its frame
// ("key d down"). False, with why in `error`, for what isn't input.
bool purr_script_event(const char *text, char *error, size_t error_size);

// Loads the script in the file at `path`. False, having said why: the file
// can't be read, or a line of it is wrong, which it names.
bool purr_script_load(const char *path);

// Whether the script loaded ends the run: it has a `quit` line.
bool purr_script_quits(void);

// Before frame `frame` (they count from 1): its lines' input, into the devices.
void purr_script_input(uint32_t frame);

// Once the frame ran: its lines' checkpoints are asked of the host
// (purr_platform_checkpoint_asked). PURR_KEEP_RUNNING, or the run's exit code:
// 0 at its `quit`, 1 when the interactive replay couldn't be written.
int purr_script_ran(uint32_t frame);

// Persistent play over stdin, written to a replay file as it goes. Wait
// returns frames to advance, 0 to quit, or -1 on transport/I/O failure. Only
// the first player reads stdin or writes the replay.
bool purr_script_interactive_open(const char *replay);
int purr_script_interactive_wait(uint32_t frame);
bool purr_script_interactive_close(uint32_t frame);
