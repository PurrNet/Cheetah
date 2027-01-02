#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_each_new)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.lists == 10);
    PURR_CHECK(world.Seen.rows == 2121);
    PURR_CHECK(world.Seen.unsaid == 10);
    PURR_CHECK(world.Seen.cells == 10);
    PURR_CHECK(world.Seen.within == 21);
    PURR_CHECK(world.Seen.looped == 100);
    PURR_CHECK(world.Seen.compared == 0);
    PURR_CHECK(world.Seen.named == 22);
    PURR_CHECK(world.Seen.kept == 10);
    purr_world_free(&world);
}
