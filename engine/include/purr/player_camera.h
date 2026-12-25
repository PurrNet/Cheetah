#pragma once

#include <stdbool.h>
#include <stdint.h>

// The player's camera, as every input of a game another program runs carries it: whole
// numbers, about as fine as a float says them, so a tick's change is small integers. What it's made of is
// compiler/src/compile.c's (add_player_camera), which reads them back: a game built for an engine whose unit isn't the
// metre says it there.

// The camera as an engine has it, by one convention for all: where it is in the engine's own world, in metres; the pitch,
// yaw and roll in degrees, in YXZ order, of a turn that looks along its +z with +y up; the field of view up and down, in
// degrees; what it's wide over what it's high; the planes, and half the height an orthographic one sees, in metres. A
// lens number its kind doesn't draw with is the one the engine's camera has all the same, and 0 where it has none.
typedef struct purr_camera_now {
    double x, y, z;
    double pitch, yaw, roll;
    float field_of_view, aspect;
    float near_clip, far_clip;
    float half_height;
    bool orthographic;
} purr_camera_now;

// The local singleton PurrCameraNow, as the input's Sample copies it
typedef struct purr_camera_sent {
    int32_t position[3]; // Tenths of a millimetre
    // 1/16777216 of a turn, each the one nearest the last, so passing a whole turn is a small change. They're read
    // modulo a turn, and wrap in 32 bits without harm
    int32_t angles[3];
    int32_t field_of_view;   // Hundredths of a degree, 0 to 180 degrees
    int32_t aspect;          // Ten-thousandths, 0 to 100,000
    int32_t near_clip;       // Millimetres, as those after it
    int32_t far_clip;
    int32_t half_height;
    bool orthographic;
    uint8_t purr_pad[3];
} purr_camera_sent;

_Static_assert(sizeof(purr_camera_sent) == 48, "PurrCameraNow's fields, side by side");

// `camera` as `now` says it, from what it was the last time. A number that is none (NaN) stays as it was, one too far to
// say is as far as can be said (2,000,000,000 of its units), and a roll of under a thousandth of a degree, the engine's
// own rounding of a camera that doesn't, is 0.
void purr_camera_send(purr_camera_sent *camera, const purr_camera_now *now);
