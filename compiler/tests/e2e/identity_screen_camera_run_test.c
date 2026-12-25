// The player's camera asked by the simulation's code, for a game written in C#
// (compiler/csharp/tests/identity-screen-camera, whose lowered Purr this is). Unity's side works each field out on the
// player's machine (identity-screen-camera.screen.expected); here the test is Unity. Where the camera is and how it's
// turned are the camera every input carries (purrCamera), which Unity's runner writes in
// tenths of a millimetre and 1/16777216 of a turn; the fields are the rest:
//   screen0  cam.localEulerAngles.x
//   screen1  cam.position.y > 1f

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity WALKER[2];

static const purr_devices NONE;

static void start(void)
{
    memset(WALKER, 0, sizeof WALKER);
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Walker(&world, e) || !purr_has_Owner(&world, e)) continue;
        const uint32_t owner = (uint32_t)purr_player_index(purr_get_Owner(&world, e).player);
        if (owner < 2u) WALKER[owner] = e;
    }
}

static purr_input sample(const purr_float3 place, const purr_float3 angles)
{
    static purr_local local;
    purr_local_init(&local);
    local.UnityScreen.screen0 = angles.x;
    local.UnityScreen.screen1 = place.y > 1.0f;
    purr_input in = purr_input_sample(&NONE, &local);
    purr_local_free(&local);
    const double turn = 16777216.0 / 360.0;
    in.purrCamera.position = (purr_int3){(int32_t)lround(place.x * 10000.0), (int32_t)lround(place.y * 10000.0),
        (int32_t)lround(place.z * 10000.0)};
    in.purrCamera.angles = (purr_int3){(int32_t)lround(angles.x * turn), (int32_t)lround(angles.y * turn),
        (int32_t)lround(angles.z * turn)};
    return in;
}

static bool near3(const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    const float e = 1e-5f;
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e && fabsf(v.z - z) <= e) return true;
    printf("    %s is (%.7g, %.7g, %.7g), not (%g, %g, %g)\n", what, v.x, v.y, v.z, x, y, z);
    return false;
}

// Each walker reads its own player's camera, in Unity's axes: the first looks 30 degrees down along x, the second along
// z with its head a quarter turn over
PURR_TEST(identity_screen_camera_run_each_walker_reads_how_its_owners_camera_is_turned)
{
    start();
    PURR_REQUIRE(purr_has_Walker(&world, WALKER[0]) && purr_has_Walker(&world, WALKER[1]));
    purr_world_set_input(&world, purr_player_from_index(0), sample(purr_f3(1.0f, 2.0f, 3.0f), purr_f3(30.0f, 90.0f, 0.0f)));
    purr_world_set_input(&world, purr_player_from_index(1), sample(purr_f3(0.0f, 0.5f, 0.0f), purr_f3(0.0f, 0.0f, 90.0f)));
    purr_world_tick(&world);
    const float level = 0.8660254f;
    const Walker a = purr_get_Walker(&world, WALKER[0]);
    PURR_CHECK(near3("eye", a.eye, 1.0f, 2.0f, 3.0f) && a.height == 2.0f && a.above);
    PURR_CHECK(near3("forward", a.forward, level, -0.5f, 0.0f) && near3("kept", a.kept, level, -0.5f, 0.0f));
    PURR_CHECK(near3("right", a.right, 0.0f, 0.0f, -1.0f) && near3("up", a.up, 0.5f, level, 0.0f));
    PURR_CHECK(a.yaw == 90.0f && a.local == 30.0f);
    PURR_CHECK(near3("flat", a.flat, 1.0f, 0.0f, 0.0f) && near3("level", a.level, 2.0f, 0.0f, -1.0f));
    PURR_CHECK(near3("turned", a.turned, 2.0f * level, -1.0f, -1.0f) && near3("back", a.back, 1.0f, 0.0f, 2.0f));
    PURR_CHECK(near3("muzzle", a.muzzle, 1.0f + 2.0f * level, 1.0f, 3.0f));
    const Walker b = purr_get_Walker(&world, WALKER[1]);
    PURR_CHECK(near3("the second's forward", b.forward, 0.0f, 0.0f, 1.0f) && !b.above);
    PURR_CHECK(near3("the second's right", b.right, 0.0f, 1.0f, 0.0f) && near3("the second's up", b.up, -1.0f, 0.0f, 0.0f));
    purr_world_free(&world);
}

// Whether two inputs say the same, by what they send (memcmp would read the camera's padding)
static bool same(const purr_input *a, const purr_input *b)
{
    uint8_t x[128], y[128];
    const uint32_t n = purr_game_api.write_input(a, x, sizeof x), m = purr_game_api.write_input(b, y, sizeof y);
    return n == m && memcmp(x, y, n) == 0;
}

// Ten ways of reading how the camera is turned are three numbers. A player who looks around, standing still with a
// camera that doesn't roll, sends the two that changed (and here the pitch again, as `localEulerAngles.x`)
PURR_TEST(identity_screen_camera_run_the_input_sends_the_angles_once)
{
    const purr_input from = sample(purr_f3(1.0f, 2.0f, 3.0f), purr_f3(30.0f, 90.0f, 0.0f));
    const purr_input turned = sample(purr_f3(1.0f, 2.0f, 3.0f), purr_f3(31.5f, 91.3f, 0.0f));
    uint8_t bytes[128];
    purr_input out;
    const uint32_t whole = purr_game_api.write_input(&from, bytes, sizeof bytes);
    PURR_REQUIRE(purr_game_api.read_input(bytes, whole, &out));
    PURR_CHECK(same(&from, &out));
    const uint32_t still = purr_game_api.write_input_delta(&from, &from, bytes, sizeof bytes);
    const uint32_t looked = purr_game_api.write_input_delta(&turned, &from, bytes, sizeof bytes);
    PURR_REQUIRE(purr_game_api.read_input_delta(bytes, looked, &from, &out));
    PURR_CHECK(same(&turned, &out));
    printf("    whole %u, most %u, still %u, looked %u bytes\n", whole, purr_game_api.max_input_bytes, still, looked);
    PURR_CHECK(whole == 28u && purr_game_api.max_input_bytes == 63u && still == 1u);
    PURR_CHECK(looked == 8u);
}
