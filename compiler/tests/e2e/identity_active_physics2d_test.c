// An object turned off and on with its 2D physics, as the C# front end lowers it (compiler/csharp/tests/
// identity-active-physics2d, whose expected Purr this game is): the plank's body leaves the physics as it goes off, and
// both it and the ground hear the exit, as Unity's 2D physics sends both (Physics2D.callbacksOnDisable); back, both hear
// the enter again.
#include "game.h"
#include "purr_test.h"

// bridge.c
bool b2t_body_in(int64_t id);

static purr_world world;

// Handles as the Setup's spawns are recorded: the ground, the plank, the keeper
static purr_entity GROUND, PLANK;

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

PURR_TEST(identity_active_physics2d_both_exits_as_it_goes_off_and_the_enter_again)
{
    purr_world_init(&world, 1.0f / 60.0f);
    GROUND = purr_entity_in_slot(&world.entities, 1);
    PLANK = purr_entity_in_slot(&world.entities, 2);
    ticks(3);
    PURR_CHECK(purr_get_Plank(&world, PLANK).enters == 1 && purr_get_Ground(&world, GROUND).enters == 1);
    PURR_CHECK(purr_has_UnityEngine_Inactive(&world, PLANK) && purr_has_Box2D_Off(&world, PLANK));
    ticks(2); // Its body out in the fourth, where Box2D says the two parted
    PURR_CHECK(!b2t_body_in(purr_get_Box2D_Body(&world, PLANK).id));
    PURR_CHECK(purr_get_Plank(&world, PLANK).exits == 1 && purr_get_Ground(&world, GROUND).exits == 1);
    ticks(1); // The keeper turns it on in the sixth
    PURR_CHECK(!purr_has_UnityEngine_Inactive(&world, PLANK) && !purr_has_Box2D_Off(&world, PLANK));
    ticks(3);
    const Plank plank = purr_get_Plank(&world, PLANK);
    PURR_CHECK(b2t_body_in(purr_get_Box2D_Body(&world, PLANK).id));
    PURR_CHECK(plank.enters == 2 && purr_get_Ground(&world, GROUND).enters == 2);
    PURR_CHECK(plank.exits == 1 && purr_get_Ground(&world, GROUND).exits == 1);
    PURR_CHECK(plank.ticks == 6); // Its Update not run in ticks 4 to 6
    purr_world_free(&world);
}
