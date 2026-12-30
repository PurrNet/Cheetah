#include <stdio.h>

#include "game.h"
#include "memory_limit.h"
#include "purr_test.h"

// A random game (kept_values_random.mjs) that checks each value it kept against what the script worked out for it, in a
// system, functions and a task over its waits. Nobody has read the game: one that grows without end stops at a memory it's
// never near, and ctest stops one that takes too long.
#define MOST_MEMORY ((size_t)1 << 30)

static purr_world world;

PURR_TEST(what_a_random_game_keeps_stays_as_it_was_read)
{
    PURR_CHECK(purr_test_limit_memory(MOST_MEMORY));
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 8; i++) purr_world_tick(&world);
    const Said said = world.Said;
    if (said.wrong || said.left) printf("seed %d: %d wrong, %d not reached: 'node kept_values_random.mjs game.purr %d' writes its game\n", RANDOM_SEED, said.wrong, said.left, RANDOM_SEED);
    PURR_CHECK(said.wrong == 0);
    PURR_CHECK(said.left == 0);
    purr_world_free(&world);
}
