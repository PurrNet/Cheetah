#pragma once

#include "purr/devices.h"
#include "purr/profile.h"

// What a frame's views run with, beside the worlds and this machine's state: the devices as this frame has
// them, and what the host lends the frame. Generated code's purr_frame takes one.
//
// The platform's devices (purr/devices.h) say what happened since the last sample, which is a tick's. A view
// reads a frame's: a button's `down` and `up` since the last frame, and how far the mouse, a touch and the
// pointer moved in it. purr_views_begin works those out, once a frame, before purr_frame:
//
//     purr_views_begin(&views, &devices);
//     views.jobs = pool;
//     purr_frame(world, previous, alpha, verified, verified_previous, verified_alpha, &local, &views);
//
// A zeroed one is a first frame's: no button was held before it.
typedef struct purr_views {
    purr_devices devices;                           // This frame's, as views read them
    purr_devices last;                              // The platform's as the last frame began
    const struct purr_jobs *jobs;                   // Optional host pool for local calculations
    const struct purr_worker_limits *worker_limits; // Optional local-worker admission limits
    purr_profile *profile;                          // Optional: where each view says how long it took
} purr_views;

// Starts a frame: `devices` are the platform's, as they are now.
void purr_views_begin(purr_views *v, const purr_devices *devices);
