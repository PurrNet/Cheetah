#include "game.h"
#include "purr_test.h"

// The game builds, with generated C's warnings as errors, and every comparison gives Purr's answer.
PURR_TEST(comparisons_settled_by_their_types_and_constants_build_and_give_their_answers)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.failed == 0);
    PURR_CHECK(world.Probe.passed == 60);
    purr_world_free(&world);
}
