#include "game.h"
#include "purr_test.h"

static purr_world world;

void readonly_aggregate_change(void) { world.Big.words.at[0] = 99; }

PURR_TEST(readonly_aggregates_avoid_recursive_stack_copies_and_preserve_value_snapshots)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Results.deep == 11 && world.Results.plain == 17);
    PURR_CHECK(world.Results.method == 17 && world.Results.methodAlias == 17);
    PURR_CHECK(world.Results.collect == 17);
    PURR_CHECK(world.Results.alias == 11 && world.Results.later == 22);
    PURR_CHECK(world.Results.external == 33 && world.Big.words.at[0] == 99);
    PURR_CHECK(world.Results.nested == 17);
    purr_world_free(&world);
}
