// A Spawn through a Prefab in a game with no prefab it can name (prefab_value_none.purr): the game compiles with no
// warning, the call makes nothing each tick, and the only entity is the dropper the scene made.

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(prefab_value_none_makes_nothing)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    uint32_t droppers = 0, others = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e)) continue;
        if (purr_has_Health(&world, e)) others++;
        if (!purr_has_Dropper(&world, e)) continue;
        droppers++;
        const Dropper d = purr_get_Dropper(&world, e);
        PURR_CHECK(d.tries == 3 && d.made == 0);
    }
    PURR_CHECK(droppers == 1 && others == 0);
    purr_world_free(&world);
}
