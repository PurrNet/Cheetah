#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(code_for_components_no_entity_has_finds_none)
{
    purr_world_init(&world, 1.0f);
    for (int tick = 0; tick < 4; tick++) purr_world_tick(&world);
    PURR_CHECK(world.Results.checks == 4 * 6);
    PURR_CHECK(world.Results.failures == 0);
    PURR_CHECK(world.Results.ran == 0);
    purr_world_free(&world);
}
