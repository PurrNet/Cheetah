#include "game.h"
#include "purr_test.h"

PURR_TEST(a_task_gets_all_of_a_long_argument)
{
    static purr_world world;
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(world.Told.count == 260);
    PURR_CHECK(world.Told.sum == INT64_C(260128730));
    purr_world_free(&world);
}
