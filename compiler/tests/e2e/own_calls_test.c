#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(a_struct_given_to_a_function_that_calls_itself_stays_its_callers)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    if (world.State.given != 3 || world.State.held != 3) printf("    given %d, held %d, expected 3 and 3\n", world.State.given, world.State.held);
    PURR_CHECK(world.State.given == 3);
    PURR_CHECK(world.State.held == 3);
}
