// Where things are in a match of each engine's world, as its recording has them (purr/replay_world.h): Unity's axes and
// metres. What's checked is what a player saw: ahead of them is ahead, and what was on their right is on their right.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "purr/replay_world.h"
#include "purr_test.h"

static const purr_replay_world UNITY = {.meter = 1.0f};
static const purr_replay_world UNREAL = {.meter = 100.0f, .z_up = true};
static const purr_replay_world GODOT = {.meter = 1.0f, .right_handed = true};
static const purr_replay_world GODOT_2D = {.meter = 100.0f, .y_down = true};

static bool at(const char *what, const purr_float3 got, const float x, const float y, const float z)
{
    if (fabsf(got.x - x) < 2e-5f && fabsf(got.y - y) < 2e-5f && fabsf(got.z - z) < 2e-5f) return true;
    printf("    %s is %.6g %.6g %.6g, not %.6g %.6g %.6g\n", what, got.x, got.y, got.z, x, y, z);
    return false;
}

static purr_float3 scaled(const purr_float3 v, const float by) { return purr_f3(v.x * by, v.y * by, v.z * by); }
static bool same(const char *what, const purr_float3 got, const purr_float3 want) { return at(what, got, want.x, want.y, want.z); }

// A place in the match, in its own units, from the camera: how far right, up and ahead of it a recording has it
static purr_float3 seen(const purr_replay_world w, const purr_replay_camera *c, const purr_float3 place)
{
    return purr_rotate_q(purr_conjugate_q(c->rotation), purr_sub_f3(purr_replay_place(w, place), c->position));
}

static purr_replay_camera camera(const purr_replay_world w, const purr_camera_now now)
{
    purr_camera_sent sent = {0};
    purr_camera_send(&sent, &now);
    purr_replay_camera c = {0};
    PURR_CHECK(purr_replay_camera_of(w, &sent, &c));
    return c;
}

PURR_TEST(a_recording_of_unitys_world_has_its_very_numbers)
{
    const purr_float3 p = purr_f3(1.1f, -2.3f, 1.0e-7f);
    const purr_quaternion q = purr_euler_q(purr_f3(0.3f, -1.2f, 0.7f));
    const purr_float3 place = purr_replay_place(UNITY, p), size = purr_replay_size(UNITY, p), axes = purr_replay_axes(UNITY, p);
    const purr_quaternion turn = purr_replay_turn(UNITY, q), up = purr_replay_upright(UNITY, q);
    PURR_CHECK(!memcmp(&place, &p, sizeof p) && !memcmp(&size, &p, sizeof p) && !memcmp(&axes, &p, sizeof p));
    PURR_CHECK(!memcmp(&turn, &q, sizeof q) && !memcmp(&up, &q, sizeof q));
}

// Each world's own ahead, right and up of a camera of no turn, as its engine says it to purr_embed_player_camera
PURR_TEST(a_recordings_camera_sees_what_the_player_saw)
{
    const purr_camera_now lens = {.field_of_view = 60.0f, .aspect = 1.5f, .near_clip = 0.3f, .far_clip = 1000.0f};
    purr_camera_now now = lens;
    now.x = 1.0, now.y = 2.0, now.z = 3.0;
    purr_replay_camera c = camera(UNITY, now);
    PURR_CHECK(at("Unity's place", c.position, 1, 2, 3));
    PURR_CHECK(at("Unity's ahead", seen(UNITY, &c, purr_f3(1, 2, 8)), 0, 0, 5));
    PURR_CHECK(at("Unity's right", seen(UNITY, &c, purr_f3(6, 2, 3)), 5, 0, 0));
    PURR_CHECK(c.field_of_view == 60.0f && c.aspect == 1.5f && c.near_clip == 0.3f && c.far_clip == 1000.0f && !c.orthographic);

    // Unreal's looks along +x, and +y is its right
    c = camera(UNREAL, now);
    PURR_CHECK(at("Unreal's place", c.position, 2, 3, 1));
    PURR_CHECK(at("Unreal's ahead", seen(UNREAL, &c, purr_f3(600, 200, 300)), 0, 0, 5));
    PURR_CHECK(at("Unreal's right", seen(UNREAL, &c, purr_f3(100, 700, 300)), 5, 0, 0));
    PURR_CHECK(at("Unreal's up", seen(UNREAL, &c, purr_f3(100, 200, 800)), 0, 5, 0));
    now.yaw = 90.0; // To its right
    c = camera(UNREAL, now);
    PURR_CHECK(at("Unreal's ahead, turned right", seen(UNREAL, &c, purr_f3(100, 700, 300)), 0, 0, 5));

    // Godot's and Three.js's look along their -z, with +x on the right: half a turn from what looks along +z
    now.yaw = 180.0;
    c = camera(GODOT, now);
    PURR_CHECK(at("Godot's ahead", seen(GODOT, &c, purr_f3(1, 2, -2)), 0, 0, 5));
    PURR_CHECK(at("Godot's right", seen(GODOT, &c, purr_f3(6, 2, 3)), 5, 0, 0));
    PURR_CHECK(at("Godot's up", seen(GODOT, &c, purr_f3(1, 7, 3)), 0, 5, 0));
    now.yaw = 90.0; // Along +x: what is behind the unturned one is on its right
    c = camera(GODOT, now);
    PURR_CHECK(at("Godot's ahead, turned right", seen(GODOT, &c, purr_f3(6, 2, 3)), 0, 0, 5));
    PURR_CHECK(at("Godot's right, turned right", seen(GODOT, &c, purr_f3(1, 2, 8)), 5, 0, 0));
    now.yaw = 180.0, now.pitch = 30.0; // Down, whichever way the world goes
    c = camera(GODOT, now);
    PURR_CHECK(at("Godot's ahead, looking down", seen(GODOT, &c, purr_f3(1, 2 - 2.5f, 3 - 4.33012702f)), 0, 0, 5));

    // A screen's y goes down, and its view is in front of it, the right way up: half a turn about the way it looks
    now = (purr_camera_now){.x = 1.0, .y = 2.0, .z = -10.0, .roll = 180.0, .aspect = 1.5f, .half_height = 3.0f, .orthographic = true};
    c = camera(GODOT_2D, now);
    PURR_CHECK(at("2D's place", c.position, 1, -2, -10));
    PURR_CHECK(at("2D's right", seen(GODOT_2D, &c, purr_f3(400, 200, 0)), 3, 0, 10));
    PURR_CHECK(at("2D's up", seen(GODOT_2D, &c, purr_f3(100, -100, 0)), 0, 3, 10));
    PURR_CHECK(c.orthographic && c.half_height == 3.0f);
}

PURR_TEST(a_player_whose_program_said_no_camera_has_none)
{
    purr_replay_camera c;
    PURR_CHECK(!purr_replay_camera_of(UNITY, &(purr_camera_sent){0}, &c));
    PURR_CHECK(!purr_replay_camera_of(UNITY, &(purr_camera_sent){.orthographic = true}, &c));
    PURR_CHECK(!purr_replay_camera_of(UNITY, &(purr_camera_sent){.half_height = 5000}, &c)); // Of perspective, with no view
    PURR_CHECK(purr_replay_camera_of(UNITY, &(purr_camera_sent){.field_of_view = 6000}, &c));
    PURR_CHECK(purr_replay_camera_of(UNITY, &(purr_camera_sent){.orthographic = true, .half_height = 5000}, &c));
}

// A thing's corner is where it was, turned as the thing is: a box's by its size, what stands on its +y by its length
PURR_TEST(a_recording_keeps_things_whole_in_every_world)
{
    static const purr_replay_world *const worlds[] = {&UNITY, &UNREAL, &GODOT, &GODOT_2D};
    const purr_quaternion turn = purr_euler_q(purr_f3(0.4f, 1.1f, -0.6f));
    const purr_float3 place = purr_f3(120, -30, 45), size = purr_f3(10, 40, 90);
    for (int i = 0; i < 4; i++) {
        const purr_replay_world w = *worlds[i];
        const purr_float3 shown = purr_replay_place(w, place), half = scaled(purr_replay_size(w, size), 0.5f);
        // Of its eight corners, each is one of the recording's
        for (int k = 0; k < 8; k++) {
            const purr_float3 corner = purr_f3(k & 1 ? 5.0f : -5.0f, k & 2 ? 20.0f : -20.0f, k & 4 ? 45.0f : -45.0f);
            const purr_float3 want = purr_replay_place(w, purr_add_f3(place, purr_rotate_q(turn, corner)));
            const purr_float3 mine = purr_rotate_q(purr_conjugate_q(purr_replay_turn(w, turn)), purr_sub_f3(want, shown));
            PURR_CHECK(same("a corner", purr_abs_f3(mine), half));
        }
        const purr_float3 top = purr_replay_place(w, purr_add_f3(place, purr_rotate_q(turn, purr_f3(0, 20, 0))));
        const purr_float3 end = purr_rotate_q(purr_replay_upright(w, turn), purr_f3(0, 20.0f / w.meter, 0));
        const purr_float3 off = purr_sub_f3(top, shown); // Its two ends are alike
        PURR_CHECK(same("a capsule's end", purr_dot_f3(off, end) < 0 ? scaled(end, -1.0f) : end, off));
    }
}
