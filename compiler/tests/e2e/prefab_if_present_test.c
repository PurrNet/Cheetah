// What `ifPresent:` gives a Spawn of a prefab (prefab_if_present.purr): set over the root's component, never added.

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(prefab_if_present_sets_and_never_adds)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    int chosen = 0, named = 0, plain = 0, others = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Enemy(&world, e)) continue;
        const int rank = purr_get_Enemy(&world, e).rank;
        if (!purr_has_Health(&world, e)) {
            plain += rank == 10 || rank == 2;
            continue;
        }
        const Health health = purr_get_Health(&world, e);
        if (rank == 10 && health.hp == 20 && health.armor == 7) chosen++;
        else if (rank == 1 && health.hp == 20 && health.armor == 8) named++;
        else others++;
    }
    PURR_CHECK(chosen == 1);
    PURR_CHECK(named == 1);
    PURR_CHECK(plain == 2);
    PURR_CHECK(others == 0);
    purr_world_free(&world);
}
