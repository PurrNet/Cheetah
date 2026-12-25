#include "game.h"
#include "purr_test.h"

enum { TICKS = 40 };

PURR_TEST(a_query_that_binds_nothing_finds_its_entities_in_order)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    int most = 0, changes = 0, first = -2;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&world);
        PURR_CHECK(world.Found.first == world.Bound.first);
        PURR_CHECK(world.Found.count == world.Bound.count);
        PURR_CHECK(world.Found.order == world.Bound.order);
        if (world.Found.count > most) most = world.Found.count;
        changes += world.Found.first != first;
        first = world.Found.first;
    }
    PURR_CHECK(most >= 18);    // Of the 32 odd numbers, those that aren't Off and no multiple of 3
    PURR_CHECK(changes > 4);   // The first leaves, and another is
    PURR_CHECK(first == -1);   // All of them have left
    purr_world_free(&world);
}

PURR_TEST(a_search_by_a_sparse_tag_finds_its_entities_in_order)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    int most = 0, changes = 0, first = -2;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&world);
        PURR_CHECK(world.FoundTagged.first == world.BoundTagged.first);
        PURR_CHECK(world.FoundTagged.count == world.BoundTagged.count);
        PURR_CHECK(world.FoundTagged.order == world.BoundTagged.order);
        if (world.FoundTagged.count > most) most = world.FoundTagged.count;
        changes += world.FoundTagged.first != first;
        first = world.FoundTagged.first;
    }
    PURR_CHECK(most >= 15);    // Of the 32 even numbers, those that aren't Muted and no multiple of 3
    PURR_CHECK(changes > 20);  // The first loses its tag each tick, and another is
    PURR_CHECK(first == -1);   // None has one left
    purr_world_free(&world);
}
