// Unity's objects kept in the simulation's collections, for a game written in C# (compiler/csharp/tests/identity-kept,
// whose lowered Purr this is, with its objects.tprefab for what Unity's bake writes of the prefabs and
// identity_kept_scene.purr for the scene that holds the Keeper).
//
// Worked out by hand: the Keeper's children are First (with a Spot), Second and Third, marked 1, 2 and 3 as it wakes.
// Each tick `total` is 1 + 2 + 3 for the lane, 10 for each of the two spots the Inspector set and 100 for the first
// key, 126; `found` gains the three children seen; First's Spot is visited by 2; and a spark is made under the
// Keeper and kept in `rows[0]` after the Keeper's own object, so `kept` is one more than the ticks.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool keeper(purr_entity *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Keeper(&world, e)) continue;
        *out = e;
        return true;
    }
    return false;
}

static int count(bool (*has)(const purr_world *, purr_entity), purr_entity *one)
{
    int n = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_entity_alive(&world.entities, e) && has(&world, e)) {
            if (one) *one = e;
            n++;
        }
    }
    return n;
}

PURR_TEST(identity_kept_reads_back_what_it_kept)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_entity k = {0};
    for (int i = 0; i < 4 && !(keeper(&k) && purr_get_Keeper(&world, k).ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(keeper(&k) && purr_get_Keeper(&world, k).ticks == 1);
    purr_entity spot = {0};
    PURR_REQUIRE(count(purr_has_Spot, &spot) == 1);
    for (int t = 1; t <= 5; t++) {
        if (t > 1) purr_world_tick(&world);
        const Keeper now = purr_get_Keeper(&world, k);
        PURR_REQUIRE(now.ticks == t);
        PURR_CHECK(now.total == 126);
        PURR_CHECK(now.found == 3 * t);
        PURR_CHECK(now.kept == t + 1);
        PURR_CHECK(purr_get_Spot(&world, spot).visits == 2 * t);
    }
    purr_world_free(&world);
}
