#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world copy;

PURR_TEST(lists_held_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    if (world.Results.firstFailure) printf("    check %d failed\n", (int)world.Results.firstFailure);
    PURR_CHECK(world.Results.checks == 7);
    PURR_CHECK(world.Results.passed == world.Results.checks);
    PURR_CHECK(purr_scratch_mark() == 0);
}

// A struct's list is the world's, like a component's own: in its snapshots and its hash.
PURR_TEST(lists_held_are_in_snapshots)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_copy(&copy, &world);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&copy) != purr_world_hash(&world));
    purr_world_tick(&copy);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
}
