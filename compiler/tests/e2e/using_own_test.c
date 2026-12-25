#include "game.h"
#include "purr_test.h"

static purr_world world;

// A name the game declares itself is the game's, though a namespace it
// imports has one too: the file's namespace, the ones around it out to the
// global one, and only then the `using` ones.
PURR_TEST(using_own_names_come_first)
{
    purr_world_init(&world, 1.0f);
    const purr_entity e = purr_entity_in_slot(&world.entities, 1);
    PURR_REQUIRE(purr_has_Body(&world, e) && purr_has_Lib_Body(&world, e) && purr_has_Lib_Hit(&world, e));
    PURR_CHECK(purr_get_Body(&world, e).at.x == 1.0f && purr_get_Body(&world, e).at.y == 2.0f);
    PURR_CHECK(purr_get_Lib_Body(&world, e).mass == 5);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.doubled == 105);     // The game's Double: 5 + 100
    PURR_CHECK(world.Seen.hit == 1000 + 3 + 6); // Hit through `using`, and Lib.Double by its name
    PURR_CHECK(world.Seen.inner == 101);        // In a namespace of the game's: its Body and its Double still
}
