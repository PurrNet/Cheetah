#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_lists)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Bag.gone == 2 && world.Bag.left == 2);
    PURR_CHECK(world.Bag.seen_left == 1); // Those taken out were of the list it began with
    purr_world_tick(&world);
    PURR_CHECK(world.Bag.found == 1 && world.Bag.all == 2);
    purr_world_free(&world);
}
