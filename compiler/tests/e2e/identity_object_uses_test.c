// Plain GameObject and Transform references in simulated code, as the C# front end lowers them
// (compiler/csharp/tests/identity-object-uses, whose expected Purr this game is): each is the match's object where it is
// set, picked, kept in a local or in a struct, found in a loop, asked whether it is on, and moved.
#include "game.h"
#include "purr_test.h"

enum { FIRST, SECOND, THIRD, FOURTH, LAMPS };

static purr_world world;

// Handles as the Setup's spawns are recorded: the four Lamps, then the Keeper
static purr_entity made(int i) { return purr_entity_in_slot(&world.entities, (uint32_t)(1 + i)); }
static int off(int i) { return purr_has_UnityEngine_Inactive(&world, made(i)); }
static Keeper keeper(void) { return purr_get_Keeper(&world, made(LAMPS)); }

PURR_TEST(identity_object_uses_are_the_matchs_objects)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    for (int i = 0; i < LAMPS; i++) PURR_CHECK(!off(i));
    PURR_CHECK(purr_entity_equal(keeper().held, made(FIRST)));
    purr_world_tick(&world); // One of two, picked by a test
    PURR_CHECK(off(SECOND) && !off(FIRST));
    purr_world_tick(&world); // A Transform's object
    PURR_CHECK(purr_entity_equal(keeper().held, made(THIRD)));
    PURR_CHECK(!off(THIRD));
    purr_world_tick(&world); // Through a local
    PURR_CHECK(off(THIRD));
    purr_world_tick(&world); // A struct's field
    PURR_CHECK(off(FOURTH));
    purr_world_tick(&world); // The nearest of a list, which was off
    PURR_CHECK(!off(SECOND) && !off(FIRST));
    purr_world_tick(&world);
    PURR_CHECK(keeper().held.birth == 0);
    purr_world_tick(&world); // Moved through a local, and a place read off one that is off
    PURR_CHECK(purr_get_Transform(&world, made(FIRST)).localPosition.x == 1.0f);
    PURR_CHECK(purr_get_Transform(&world, made(FIRST)).localPosition.z == 3.0f);
    PURR_CHECK(keeper().reach == 7.0f);
    PURR_CHECK(keeper().on == 8);
    purr_world_tick(&world); // One found, kept in a field and turned
    PURR_CHECK(purr_entity_equal(keeper().held, made(THIRD)) && !off(THIRD));
    purr_world_free(&world);
}
