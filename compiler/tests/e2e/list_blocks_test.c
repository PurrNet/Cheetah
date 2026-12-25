// A list's methods that take a block (list_blocks.purr): what each gives is held there to the loop a person would write.

#include "game.h"
#include "purr_test.h"

#include <string.h>

static purr_world world;

PURR_TEST(list_blocks_are_their_loops)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(world.Seen.firstFailure == 0);
    PURR_CHECK(world.Seen.checks > 3000);
    PURR_CHECK(world.Seen.places > 0); // Others had an entity to ask of
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.said)), "6 of 6, none") == 0);
    purr_world_free(&world);
}
