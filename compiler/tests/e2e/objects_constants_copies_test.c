#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_constants_copies)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.W.o == 3442);
    PURR_CHECK(world.W.p == 3299);
    PURR_CHECK(world.W.q == 559);
    PURR_CHECK(world.W.r == 8888);
    PURR_CHECK(world.W.s == 835);
    purr_world_free(&world);
}
