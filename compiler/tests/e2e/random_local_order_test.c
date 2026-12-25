#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(random_local_declarations_preserve_match_rolls)
{
    purr_world world = {0};
    purr_world snapshot = {0};
    purr_world_start_seeded(&world, 1.0f / 60.0f, NULL, 777u);
    PURR_CHECK(world.Dice.fixed.state == purr_random_seeded(42).state);
    for (int tick = 0; tick < 10; tick++) purr_world_tick(&world);
    purr_world_copy(&snapshot, &world);
    for (int tick = 0; tick < 20; tick++) {
        purr_world_tick(&world);
        purr_world_tick(&snapshot);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&snapshot));
    }
    const uint64_t hash = purr_world_hash(&world);
    printf("    hash: %" PRIu64 "\n", hash);
    PURR_CHECK(hash == UINT64_C(12434072615918246790));
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
