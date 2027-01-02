// Every loop of foreach_random.mjs ends as the one that asks for the count and the item each round; and a match taken back does
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world, before;

PURR_TEST(random_loops_end_as_ones_that_ask_each_round)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&before, 1.0f / 60.0f);
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
    purr_world_copy(&before, &world);
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
    PURR_CHECK(world.Said.ran > 20);
    PURR_CHECK(world.Said.wrong == 0);
    if (world.Said.wrong) printf("%d of %d are wrong, %d first\n", world.Said.wrong, world.Said.ran, world.Said.first);
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&world, &before);
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == hash);
    purr_world_free(&before);
    purr_world_free(&world);
}
