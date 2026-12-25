#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(directives_read_the_branches_for_this_purr)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Picked.a == 1);
    PURR_CHECK(world.Picked.b == 2);
    PURR_CHECK(world.Picked.c == 3);
    PURR_CHECK(world.Picked.d == 5);
    purr_world_free(&world);
}
