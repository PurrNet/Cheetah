#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world, copy;

// An [InPlace] struct's `mut` methods on a list's element and a map's value (in_place.purr): each tick holds what
// taking the element out and putting it back gives, and a world copied meanwhile goes on as the one it was copied from.
PURR_TEST(a_mut_method_changes_an_element_where_it_is)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_init(&copy, 1.0f / 30.0f);
    for (int tick = 1; tick <= 60; tick++) {
        purr_world_tick(&world);
        PURR_CHECK(world.Said.ticks == tick);
        PURR_CHECK(world.Said.wrong == 0);
        PURR_CHECK(world.Said.past == 3 * tick); // Three rows, and nothing past them
        PURR_CHECK(world.Said.looped == 4 * tick);
        PURR_CHECK(world.Said.own == 0 + 1 + 49 * 10 + 0 + 49 * 100);
        PURR_CHECK(tick % 2 ? world.Said.nested == -1 : world.Said.nested >= 0);
        // Rolled back halfway, and run again
        if (tick == 30) purr_world_copy(&copy, &world);
    }
    const uint64_t hash = purr_world_hash(&world);
    for (int tick = 31; tick <= 60; tick++) purr_world_tick(&copy);
    PURR_CHECK(purr_world_hash(&copy) == hash);
    purr_world_free(&copy);
    purr_world_free(&world);
}
