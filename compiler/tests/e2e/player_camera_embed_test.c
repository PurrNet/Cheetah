// player_camera.purr built for another program (EMBED): the camera the host writes into PurrCameraNow goes into every
// input, whatever the game reads, comes back from PlayerCamera.Of in metres, degrees and a rotation, and a delta of it
// is a bit while nothing moved and a few bytes while it does.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/session.h"
#include "purr_test.h"

extern const purr_game purr_game_api;

static const purr_devices NONE;

static PurrCameraSent camera(const int x, const int y, const int z, const int pitch, const int yaw)
{
    PurrCameraSent c = {0};
    c.position = (purr_int3){x, y, z};
    c.angles = (purr_int3){pitch, yaw, 0};
    c.lens.fieldOfView = 6000;
    c.lens.aspect = 17778;
    c.lens.nearClipPlane = 300;
    c.lens.farClipPlane = 1000000;
    c.lens.orthographicSize = 5000;
    return c;
}

static purr_input sample(const PurrCameraSent c)
{
    static purr_local local;
    purr_local_init(&local);
    local.PurrCameraNow.camera = c;
    const purr_input in = purr_input_sample(&NONE, &local);
    purr_local_free(&local);
    return in;
}

static bool near(const char *what, const float got, const float want)
{
    if (fabsf(got - want) <= 1e-5f * fmaxf(1.0f, fabsf(want))) return true;
    printf("    %s is %.9g, not %.9g\n", what, got, want);
    return false;
}

// The match reads all of it, so a guess has to have it right (purr_game.give_unread)
PURR_TEST(player_camera_read_whole_is_part_of_a_guess) { PURR_CHECK(!purr_game_api.give_unread); }

// Sample copies what the host wrote, last, though the game declares no input
PURR_TEST(player_camera_sample_copies_the_hosts_camera)
{
    const PurrCameraSent c = camera(15000, -2500, 420, -1820 * 256, 16384 * 256);
    const purr_input in = sample(c);
    PURR_CHECK(memcmp(&in.purrCamera.position, &c.position, sizeof c.position) == 0);
    PURR_CHECK(memcmp(&in.purrCamera.angles, &c.angles, sizeof c.angles) == 0);
    PURR_CHECK(in.purrCamera.lens.fieldOfView == 6000 && in.purrCamera.lens.farClipPlane == 1000000);
}

// Match code reads another player's camera: metres, degrees, and Unity's rotation of its angles (a turn past 360
// degrees, as the host keeps them unwrapped, is the same turn)
PURR_TEST(player_camera_of_reads_each_players_input_in_the_world)
{
    static purr_world world;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    purr_world_set_input(&world, purr_player_from_index(1), sample(camera(15000, -2500, 420, 0, 16777216 + 4194304)));
    purr_world_tick(&world);
    const Seen s = world.Seen;
    PURR_CHECK(near("x", s.place.x, 1.5f) && near("y", s.place.y, -0.25f) && near("z", s.place.z, 0.042f));
    const float half = 0.70710678f; // A quarter turn about y
    PURR_CHECK(near("rotation y", s.turn.value.y, half) && near("rotation w", s.turn.value.w, half));
    PURR_CHECK(near("rotation x", s.turn.value.x, 0.0f) && near("rotation z", s.turn.value.z, 0.0f));
    PURR_CHECK(near("fov", s.fov, 60.0f) && near("aspect", s.aspect, 1.7778f));
    PURR_CHECK(near("near", s.near, 0.3f) && near("far", s.far, 1000.0f) && near("size", s.size, 5.0f) && !s.ortho);
    purr_world_free(&world);
}

static uint32_t delta_bytes(const purr_input *now, const purr_input *was)
{
    uint8_t bytes[256];
    const uint32_t n = purr_game_api.write_input_delta(now, was, bytes, sizeof bytes);
    purr_input back;
    PURR_CHECK(n > 0 && purr_game_api.read_input_delta(bytes, n, was, &back));
    PURR_CHECK(memcmp(&back.purrCamera, &now->purrCamera, sizeof back.purrCamera) == 0);
    return n;
}

// What a tick of it costs: a bit while it's still; a walking, looking camera a few bytes; a lens that changed too
PURR_TEST(player_camera_deltas_are_small)
{
    // Walking at 5 m/s at 60 ticks, looking about
    const purr_input still = sample(camera(15000, 17000, 420, -1820 * 256, 16384 * 256));
    const purr_input walked = sample(camera(15834, 17000, 523, -1850 * 256 + 37, 16584 * 256 + 113));
    purr_input zoomed = walked;
    zoomed.purrCamera.lens.fieldOfView = 4000;
    const uint32_t a = delta_bytes(&still, &still), b = delta_bytes(&walked, &still), c = delta_bytes(&zoomed, &still);
    printf("    player camera delta: still %u B, walking %u B, walking and zooming %u B\n", a, b, c);
    PURR_CHECK(a == 1u);
    PURR_CHECK(b <= 9u);
    PURR_CHECK(c <= b + 3u);
}
