#include "game.h"
#include "purr_test.h"

PURR_TEST(arrays_of_forward_structs_have_their_values_and_layout)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    const Shelf shelf = world.Rack.shelf;
    PURR_CHECK(world.Seen.total == 24);
    PURR_CHECK(shelf.bags.at[0].items.at[0].at[1].used);
    PURR_CHECK(shelf.bags.at[0].items.at[0].at[1].value == 5);
    PURR_CHECK(shelf.bags.at[1].items.at[1].at[2].used);
    PURR_CHECK(shelf.bags.at[1].items.at[1].at[2].value == 19);
    PURR_CHECK(!shelf.bags.at[0].items.at[1].at[2].used);
    PURR_CHECK(shelf.bags.at[0].items.at[1].at[2].value == 0);
    PURR_CHECK(sizeof(Bag) == 2 * 3 * sizeof(Item));
    PURR_CHECK(sizeof(Shelf) == 2 * sizeof(Bag));
    purr_world_free(&world);
}
