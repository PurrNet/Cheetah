#include "game.h"
#include "purr_test.h"

PURR_TEST(lists_from_names)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Saw.added == 433 && world.Saw.set == 911);
    PURR_CHECK(world.Saw.fields == 911 && world.Saw.taken == 233);
    PURR_CHECK(world.Saw.mapped == 911 && world.Saw.cleared == 33);
    PURR_CHECK(world.Saw.array == 911 && world.Saw.deep == 711);
    PURR_CHECK(world.Saw.kept == 911 && world.Saw.chosen == 43);
    purr_world_free(&world);
}
