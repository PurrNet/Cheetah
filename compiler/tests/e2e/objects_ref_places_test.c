#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_ref_places)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.checks == 9);
}
