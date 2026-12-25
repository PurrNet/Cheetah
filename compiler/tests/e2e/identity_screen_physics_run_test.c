// A ray through the player's pointer, cast into the scene's physics, for a game written in C#
// (compiler/csharp/tests/identity-screen-physics, whose lowered Purr this is), run with the Box3D package:
// `Physics.Raycast(Camera.main.ScreenPointToRay(Input.mousePosition), out hit)`. The ray is a field of the owner's
// input, which Unity's camera works out on the owner's machine (identity-screen-physics.screen.expected); here the
// test is Unity and sets it as the sampler would. The query is the simulation's, on what the ray says.
//
// The scene (Rules.cs): the floor, its top at y 0.5; a ledge about (5, 1, 0), its top at y 1.5, with a Target on it.
// Each player who joins gets a Picker. The queries run before the step, so they meet the bodies from the tick after
// the one that made them.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity PICKER[2]; // Each player's own
static purr_entity TARGET;

static const purr_devices NONE;

static void find(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Target(&world, e)) TARGET = e;
        if (purr_has_Picker(&world, e) && purr_has_Owner(&world, e)) {
            const uint32_t owner = (uint32_t)purr_player_index(purr_get_Owner(&world, e).player);
            if (owner < 2u) PICKER[owner] = e;
        }
    }
}

static void start(void)
{
    memset(PICKER, 0, sizeof PICKER);
    TARGET = (purr_entity){0};
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    find();
}

// The ray one machine's camera casts through its pointer this frame, as the sampler keeps it: where it starts, and the
// pitch and yaw it goes along, in degrees
typedef struct Cast {
    purr_float3 origin;
    purr_float2 angles;
} Cast;

static purr_input sample(const Cast ray)
{
    static purr_local local;
    purr_local_init(&local);
    local.UnityScreen.screen0 = ray.origin;
    local.UnityScreen.screen1 = ray.angles;
    const purr_input in = purr_input_sample(&NONE, &local);
    purr_local_free(&local);
    return in;
}

static void tick(const Cast first, const Cast second)
{
    purr_world_set_input(&world, purr_player_from_index(0), sample(first));
    purr_world_set_input(&world, purr_player_from_index(1), sample(second));
    purr_world_set_server_input(&world, sample((Cast){{0.0f, 0.0f, 0.0f}, {270.0f, 0.0f}}));
    purr_world_tick(&world);
}

static bool near3(const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    const float e = 1e-4f;
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e && fabsf(v.z - z) <= e) return true;
    printf("    %s is (%.7g, %.7g, %.7g), not (%g, %g, %g)\n", what, v.x, v.y, v.z, x, y, z);
    return false;
}

static bool near1(const char *what, const float v, const float x)
{
    if (fabsf(v - x) <= 1e-4f) return true;
    printf("    %s is %.7g, not %g\n", what, v, x);
    return false;
}

// Each picker's ray is its owner's: the first player points at the ledge from 10 meters up, the second at the floor
PURR_TEST(identity_screen_physics_run_each_picker_casts_the_ray_its_owner_points)
{
    start();
    PURR_REQUIRE(purr_has_Picker(&world, PICKER[0]) && purr_has_Picker(&world, PICKER[1]));
    PURR_REQUIRE(purr_has_Target(&world, TARGET));
    const Cast at_ledge = {{5.0f, 10.0f, 0.0f}, {90.0f, 0.0f}};
    const Cast at_floor = {{-3.0f, 10.0f, 2.0f}, {90.0f, 0.0f}};
    tick(at_ledge, at_floor);
    const Picker a = purr_get_Picker(&world, PICKER[0]);
    const Picker b = purr_get_Picker(&world, PICKER[1]);
    PURR_CHECK(a.hit && near3("the first's point", a.point, 5.0f, 1.5f, 0.0f) && near1("the first's distance", a.distance, 8.5f));
    PURR_CHECK(b.hit && near3("the second's point", b.point, -3.0f, 0.5f, 2.0f) && near1("the second's distance", b.distance, 9.5f));
    // The same ray, a reach given: what it met is the ledge's Target for the first, the floor for the second
    PURR_CHECK(purr_get_Target(&world, TARGET).picked == 1);
    tick(at_ledge, at_floor);
    PURR_CHECK(purr_get_Target(&world, TARGET).picked == 2);
    // The first points up, at nothing; the second at the ledge, which counts on it
    tick((Cast){{5.0f, 10.0f, 0.0f}, {270.0f, 0.0f}}, at_ledge);
    PURR_CHECK(!purr_get_Picker(&world, PICKER[0]).hit && purr_get_Picker(&world, PICKER[1]).hit);
    PURR_CHECK(purr_get_Target(&world, TARGET).picked == 3);
    purr_world_free(&world);
}
