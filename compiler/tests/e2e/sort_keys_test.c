#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(sort_keys_give_the_comparison_s_order)
{
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(world.Seen.firstFailure == 0);
    PURR_CHECK(world.Seen.checks == 19 * 4 + 5);
    PURR_CHECK(world.Seen.passed == world.Seen.checks);
}
