#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_index)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(world.Seen.ores == 401 && world.Seen.n == 49 && world.Seen.first == 49);
    purr_world_free(&world);
}
