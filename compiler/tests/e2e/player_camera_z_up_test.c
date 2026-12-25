// A camera of a world that is z up, in centimeters (settings zUp and meter, Unreal's): its place comes back in
// centimeters, and its turn, which any host's looks along +z of with +y up, in that world: angles of zero look along +x
// with +z up. Simulated code's own reads of it come to the same bits.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static const purr_devices NONE;

static bool near(const char *what, const float got, const float want)
{
    if (fabsf(got - want) <= 1e-5f * fmaxf(1.0f, fabsf(want))) return true;
    printf("    %s is %.9g, not %.9g\n", what, got, want);
    return false;
}

static bool points(const char *what, const purr_quaternion turn, const purr_float3 way, const float x, const float y, const float z)
{
    const purr_float3 at = purr_rotate_q(turn, way);
    if (fabsf(at.x - x) < 1e-6f && fabsf(at.y - y) < 1e-6f && fabsf(at.z - z) < 1e-6f) return true;
    printf("    %s is %.9g %.9g %.9g, not %.9g %.9g %.9g\n", what, at.x, at.y, at.z, x, y, z);
    return false;
}

static Seen seen(purr_world *world, const int pitch, const int yaw)
{
    static purr_local local;
    purr_local_init(&local);
    PurrCameraSent *c = &local.PurrCameraNow.camera;
    c->position = (purr_int3){15000, -2500, 420};
    c->angles = (purr_int3){pitch, yaw, 0};
    c->lens.fieldOfView = 6000;
    c->lens.nearClipPlane = 100;
    c->lens.farClipPlane = 1000000;
    c->lens.orthographicSize = 5000;
    purr_world_set_input(world, purr_player_from_index(1), purr_input_sample(&NONE, &local));
    purr_local_free(&local);
    purr_world_tick(world);
    return world->Seen;
}

PURR_TEST(player_camera_of_a_z_up_world_in_centimeters)
{
    static purr_world world;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    purr_world_tick(&world);
    const purr_float3 forward = purr_f3(0.0f, 0.0f, 1.0f), up = purr_f3(0.0f, 1.0f, 0.0f), right = purr_f3(1.0f, 0.0f, 0.0f);
    const int quarter = 4194304;
    Seen s = seen(&world, 0, 0);
    PURR_CHECK(near("x", s.place.x, 150.0f) && near("y", s.place.y, -25.0f) && near("z", s.place.z, 4.2f));
    PURR_CHECK(near("near", s.near, 10.0f) && near("far", s.far, 100000.0f) && near("size", s.size, 500.0f) && near("fov", s.fov, 60.0f));
    PURR_CHECK(points("forward", s.turn, forward, 1.0f, 0.0f, 0.0f));
    PURR_CHECK(points("up", s.turn, up, 0.0f, 0.0f, 1.0f));
    PURR_CHECK(points("right", s.turn, right, 0.0f, 1.0f, 0.0f));
    PURR_CHECK(memcmp(&world.Read.place, &s.place, sizeof s.place) == 0 && memcmp(&world.Read.turn, &s.turn, sizeof s.turn) == 0);
    PURR_CHECK(world.Read.near == s.near && world.Read.far == s.far && world.Read.size == s.size);
    s = seen(&world, 0, quarter); // A quarter turn to the right, then down
    PURR_CHECK(points("forward, turned", s.turn, forward, 0.0f, 1.0f, 0.0f));
    PURR_CHECK(points("up, turned", s.turn, up, 0.0f, 0.0f, 1.0f));
    s = seen(&world, quarter, 0);
    PURR_CHECK(points("forward, looking down", s.turn, forward, 0.0f, 0.0f, -1.0f));
    PURR_CHECK(memcmp(&world.Read.turn, &s.turn, sizeof s.turn) == 0);
    // ...and by a function a system calls, a task it started and an event's code after a wait
    PURR_CHECK(memcmp(&world.Helped.place, &s.place, sizeof s.place) == 0);
    for (int i = 0; i < 3; i++) s = seen(&world, 0, 0);
    PURR_CHECK(memcmp(&world.Helped.event, &s.place, sizeof s.place) == 0 && memcmp(&world.Helped.later, &s.place, sizeof s.place) == 0);
    purr_world_free(&world);
}
