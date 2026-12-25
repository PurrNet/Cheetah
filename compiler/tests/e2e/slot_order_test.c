#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// A call that moves the element its statement changes (slot_order.purr) runs before the element is found.
PURR_TEST(a_call_that_moves_an_element_runs_before_it_is_changed)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int tick = 1; tick <= 40; tick++) purr_world_tick(&world);
    PURR_CHECK(world.Said.ticks >= 39);
    if (world.Said.wrong) printf("    %d wrong, the first is %d\n", (int)world.Said.wrong, (int)world.Said.first);
    PURR_CHECK(world.Said.wrong == 0);
    purr_world_free(&world);
}
