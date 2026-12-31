#include "game.h"
#include "purr_test.h"

static purr_world world, copy;

// A property of an element (element_properties.purr): each tick holds what taking the element out, setting it and
// putting it back gives, and a world copied meanwhile goes on as the one it was copied from
PURR_TEST(an_elements_property_is_set_where_it_is)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_init(&copy, 1.0f / 30.0f);
    for (int tick = 1; tick <= 20; tick++) {
        purr_world_tick(&world);
        PURR_CHECK(world.Said.ticks == tick);
        PURR_CHECK(world.Said.wrong == 0);
        PURR_CHECK(world.Said.past == 2 * 100 + 2 * 10 + 2); // As many as there were
        PURR_CHECK(world.Said.own == 9 * 100 + 3 * 10 + 0);
        PURR_CHECK(world.Kept.r.two.at[1].stored == 8 * tick);
        PURR_CHECK(world.Kept.r.turn == 4 * tick);
        PURR_CHECK(purr_list_count(world.Kept.r.rows) == 2 && ((const Row *)purr_list_at(world.Kept.r.rows, 0, sizeof(Row)))->stored == 1 + 102 * tick);
        PURR_CHECK(((const Row *)purr_list_at(world.Kept.r.others, 0, sizeof(Row)))->stored == 3 + 304 * tick);
        PURR_CHECK(((const Row *)purr_list_at(world.Kept.r.more, 1, sizeof(Row)))->stored == 3 + 304 * tick);
        if (tick == 10) purr_world_copy(&copy, &world); // Rolled back halfway, and run again
    }
    for (int tick = 11; tick <= 20; tick++) purr_world_tick(&copy);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    purr_world_free(&copy);
    purr_world_free(&world);
}
