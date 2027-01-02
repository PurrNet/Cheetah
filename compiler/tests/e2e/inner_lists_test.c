#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world, copy;

// Lists inside other containers' elements, changed by the functions they're handed to and sorted (inner_lists.purr):
// each tick holds what taking the list out and putting it back gives, and a world copied meanwhile goes on the same.
PURR_TEST(an_inner_list_is_changed_where_it_is)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_init(&copy, 1.0f / 30.0f);
    for (int tick = 1; tick <= 60; tick++) {
        purr_world_tick(&world);
        PURR_CHECK(world.Said.ticks == tick);
        PURR_CHECK(world.Said.wrong == 0);
        PURR_CHECK(world.Said.past == tick); // -1, -1 and three hands
        PURR_CHECK(world.Said.nested == tick);
        PURR_CHECK(world.Said.own == 50 * 1000 + 50);
        PURR_CHECK(world.Said.sorted == 451541); // By how many they have, then by the first and that, the most first
        if (tick == 30) purr_world_copy(&copy, &world);
    }
    const uint64_t hash = purr_world_hash(&world);
    for (int tick = 31; tick <= 60; tick++) purr_world_tick(&copy);
    PURR_CHECK(purr_world_hash(&copy) == hash);
    purr_world_free(&copy);
    purr_world_free(&world);
}
