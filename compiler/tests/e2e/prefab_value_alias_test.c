// A Prefab<Player> whose prefab's root names the component through an alias (prefab_value_alias.purr): the value names
// the prefab, and the Spawn through it makes it once, with the root's value.

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(prefab_value_alias_names_the_prefab)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    uint32_t holders = 0, players = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e)) continue;
        if (purr_has_Player(&world, e)) {
            players++;
            PURR_CHECK(purr_get_Player(&world, e).hp == 9);
        }
        if (!purr_has_Holder(&world, e)) continue;
        holders++;
        PURR_CHECK(purr_get_Holder(&world, e).made == 1);
    }
    PURR_CHECK(holders == 1 && players == 1);
    purr_world_free(&world);
}
