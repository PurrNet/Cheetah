#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "purr/profile.h"

// What a host's frame spends its time on, as the host marks it.
typedef enum purr_frame_part {
    PURR_FRAME_INPUT, // Polling the devices
    PURR_FRAME_MATCH, // The session's update: the match's ticks, and its netcode
    PURR_FRAME_VIEWS, // purr_frame: the views, and local tasks
    PURR_FRAME_OTHER, // Whatever else the host does in a frame, up to purr_profile_report_end
    PURR_FRAME_PARTS,
} purr_frame_part;

// A bounded, host-owned capture. Timing is wall-clock CPU work within the
// host callback, never simulated frame time or an estimate of display FPS.
// Collection is independent of whoever else reads the profile and survives
// its clears.
#define PURR_PROFILE_REPORT_ROWS 8192u
#define PURR_PROFILE_REPORT_SOURCE_BYTES (1024u * 1024u)
#define PURR_PROFILE_REPORT_SAMPLES 4096u

typedef struct purr_profile_report {
    void *state;
} purr_profile_report;

typedef struct purr_profile_report_info {
    const char *title, *compiler;
    const char *executable_sha256; // NULL when unavailable, not a layout hash.
    const uint8_t *simulation; // 32 bytes, or NULL.
    uint64_t layout_hash;
    uint32_t total_frames, warmup, player, players, threads;
    uint32_t width, height;
    float scale_x, scale_y;
    bool optimized, sanitized;
    int exit_code;
} purr_profile_report_info;

// Call only for measured frames. Begin snapshots the current cumulative
// counters before starting the clock; end stops the clock before collecting.
void purr_profile_report_begin(purr_profile_report *r, const purr_profile *p, uint32_t frame);
void purr_profile_report_mark(purr_profile_report *r, purr_frame_part part);
void purr_profile_report_end(purr_profile_report *r, const purr_profile *p);
// A tick that ran beside a frame took this long on its own thread (purr_session_alongside_ns): a distribution
// apart, as it overlaps frames and is in none of their parts.
void purr_profile_report_alongside(purr_profile_report *r, double ms);
bool purr_profile_report_write(const purr_profile_report *r, FILE *out, const purr_profile_report_info *info);
void purr_profile_report_free(purr_profile_report *r);
