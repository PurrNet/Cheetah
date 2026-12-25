#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(constant_conditions_keep_their_reachable_paths)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.returns == 21);
    PURR_CHECK(world.Seen.switches == 34);
    PURR_CHECK(world.Seen.filled == 11);
    PURR_CHECK(world.Seen.fillElse == 12);
    PURR_CHECK(world.Seen.fillLoop == 13);
    PURR_CHECK(world.Seen.fromAnd == 14 && world.Seen.afterAnd == 14);
    PURR_CHECK(world.Seen.fromOr == 14 && world.Seen.afterOr == 14);
    PURR_CHECK(world.Seen.skippedCalls == 0);
    PURR_CHECK(world.Seen.skippedSum == 35);
}
