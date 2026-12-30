#include "game.h"
#include "purr_test.h"

static uint32_t alive(const purr_world *world)
{
    uint32_t all = 0;
    for (size_t i = 0; i < sizeof world->purr_stores / sizeof world->purr_stores[0]; i++) all += world->purr_stores[i].live_count;
    return all;
}

PURR_TEST(objects_made)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int tick = 0; tick < 4; tick++) purr_world_tick(&world);
    PURR_CHECK(world.Table.edited == 2 && world.Table.set == 1 && world.Table.tried == 70);
    PURR_CHECK(world.Table.later == 12 && world.Table.last == 71 && world.Table.arms == 1112);
    PURR_CHECK(alive(&world) == 4u); // The table's two, the first hand's, and the one the others share
    for (int tick = 0; tick < 6; tick++) purr_world_tick(&world);
    PURR_CHECK(world.Table.alone == 12);
    PURR_CHECK(alive(&world) == 3u); // The table's two, and the third hand's
    purr_world_free(&world);
}
