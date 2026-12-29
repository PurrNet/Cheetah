#pragma once

// Where things are in a match, as its recording has them. A recording's world is Unity's: left-handed, y up, z forward,
// in metres (RECORDING_FORMAT.md). A game's own is its engine's, as its settings say (meter, zUp, rightHanded, yDown), so
// its replay file turns every place, turn and size it shows into a recording's, and each player's camera with them: a
// world shown in a mirror would have a player who turns right turn left. The match itself is never touched by any of it.

#include <stdbool.h>

#include "purr/math.h"
#include "purr/player_camera.h"

typedef struct purr_replay_world {
    float meter;       // How many of the game's units one is
    bool z_up;         // Its up is +z and its forward +x, as Unreal's
    bool right_handed; // Its z goes the other way, as Godot's and Three.js's
    bool y_down;       // Its y goes down, as a screen's: Godot's 2D
} purr_replay_world;

// One of its directions, or a thing's size along each of its own axes
static inline purr_float3 purr_replay_axes(const purr_replay_world w, const purr_float3 v)
{
    return w.z_up ? purr_f3(v.y, v.z, v.x) : v;
}

static inline purr_float3 purr_replay_place(const purr_replay_world w, const purr_float3 place)
{
    const purr_float3 p = purr_replay_axes(w, purr_f3(place.x / w.meter, place.y / w.meter, place.z / w.meter));
    return w.y_down ? purr_f3(p.x, -p.y, p.z) : w.right_handed ? purr_f3(p.x, p.y, -p.z) : p;
}

static inline purr_float3 purr_replay_size(const purr_replay_world w, const purr_float3 size)
{
    return purr_replay_axes(w, purr_f3(size.x / w.meter, size.y / w.meter, size.z / w.meter));
}

// A turn seen in the mirror the world is
static inline purr_quaternion purr_replay_mirrored(const purr_replay_world w, const purr_quaternion q)
{
    return w.y_down ? purr_q(-q.value.x, q.value.y, -q.value.z, q.value.w)
        : w.right_handed ? purr_q(-q.value.x, -q.value.y, q.value.z, q.value.w) : q;
}

static inline purr_quaternion purr_replay_turn(const purr_replay_world w, const purr_quaternion q)
{
    return purr_replay_mirrored(w, w.z_up ? purr_q(q.value.y, q.value.z, q.value.x, q.value.w) : q);
}

// The turn of what stands along its own +y in the game as in a recording, whichever way the world's up is: a capsule
static inline purr_quaternion purr_replay_upright(const purr_replay_world w, const purr_quaternion q)
{
    return purr_replay_mirrored(w, w.z_up ? purr_mul_q(purr_q(-0.5f, -0.5f, -0.5f, 0.5f), q) : q);
}

// A player's camera, as a recording's camera stream has one: in metres, looking along its own +z, up its +y
typedef struct purr_replay_camera {
    purr_float3 position;
    purr_quaternion rotation;
    float field_of_view, aspect, near_clip, far_clip, half_height;
    bool orthographic;
} purr_replay_camera;

// The camera a player's input carries (purr/player_camera.h). False: their program never said one, so there's nothing to
// look through
static inline bool purr_replay_camera_of(const purr_replay_world w, const purr_camera_sent *sent, purr_replay_camera *out)
{
    if (sent->orthographic ? sent->half_height <= 0 : sent->field_of_view <= 0) return false;
    const purr_replay_world metres = {.meter = 1.0f, .z_up = w.z_up, .right_handed = w.right_handed, .y_down = w.y_down};
    const float degree = 0.000021457672119140625f * 0.017453292f;
    // An angle is the turn's 24 bits, as the host keeps it unwrapped. A world that's z up has the turn as one that's y up
    // does (purr_embed_player_camera), so that much is a recording's already
    const purr_quaternion turn = purr_euler_q(purr_f3((float)(sent->angles[0] & 0xFFFFFF) * degree,
        (float)(sent->angles[1] & 0xFFFFFF) * degree, (float)(sent->angles[2] & 0xFFFFFF) * degree));
    // In the mirror it looks along its -z where the mirror turns z, and is upside down where it turns y: half a turn undoes it
    const purr_quaternion back = w.y_down ? purr_q(0, 0, 1, 0) : purr_q(0, 1, 0, 0), seen = purr_replay_mirrored(w, turn);
    *out = (purr_replay_camera){
        .position = purr_replay_place(metres, purr_f3((float)(sent->position[0] / 10000.0), (float)(sent->position[1] / 10000.0),
                                                      (float)(sent->position[2] / 10000.0))),
        .rotation = w.y_down || w.right_handed ? purr_mul_q(seen, back) : seen,
        .field_of_view = (float)sent->field_of_view / 100.0f,
        .aspect = (float)sent->aspect / 10000.0f,
        .near_clip = (float)sent->near_clip / 1000.0f,
        .far_clip = (float)sent->far_clip / 1000.0f,
        .half_height = (float)sent->half_height / 1000.0f,
        .orthographic = sent->orthographic,
    };
    return true;
}
