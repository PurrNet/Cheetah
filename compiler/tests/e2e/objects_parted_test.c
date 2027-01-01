#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_parted)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Table.kept == 1 && world.Table.own == 2);
    PURR_CHECK(world.Table.same == 8); // The list is another, and what's in it is the same
    PURR_CHECK(world.Table.mapped == 12);
    PURR_CHECK(world.Table.seated == 10);
    PURR_CHECK(world.Table.plain == 23);
    PURR_CHECK(world.Table.places == 111);
    purr_world_free(&world);
}
