// Loops in loops over long and short lists (loops_in_loops.purr): the numbers are what the same loops come to over plain arrays.
// A world's long list is in pieces, and an inner loop once wrote it as if it were in one: through no address at all.

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(loops_in_loops_know_each_list)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
    PURR_CHECK(world.Log.count == 60000 && world.Log.written == 30003);
    PURR_CHECK(world.Log.read == 480021);
    PURR_CHECK(world.Log.deep == 69);
    PURR_CHECK(world.Log.asked == 21);
    purr_world_free(&world);
}
