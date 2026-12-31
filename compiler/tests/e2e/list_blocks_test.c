// A list's methods that take a block (list_blocks.purr): what each gives is held there to the loop a person would write.

#include "game.h"
#include "purr_test.h"

#include <string.h>

static purr_world world;

// What isn't set in a tick is no 0 by luck
static void leave_marks(void)
{
    volatile unsigned char marks[32768];
    for (size_t i = 0; i < sizeof marks; i++) marks[i] = 0x55;
}

PURR_TEST(list_blocks_are_their_loops)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 8; i++) {
        leave_marks();
        purr_world_tick(&world);
    }
    PURR_CHECK(world.Seen.firstFailure == 0);
    PURR_CHECK(world.Seen.checks > 3000);
    PURR_CHECK(world.Seen.places > 0); // Others had an entity to ask of
    PURR_CHECK(world.Seen.waited == 1);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.said)), "6 of 6, none") == 0);
    purr_world_free(&world);
}
