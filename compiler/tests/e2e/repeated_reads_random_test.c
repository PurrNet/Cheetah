#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "memory_limit.h"
#include "purr/jobs.h"
#include "purr_test.h"

// A random game (repeated_reads_random.mjs) on one thread and on a pool whose second thread always goes first, which
// must give one world, tick by tick. What it prints is the same for a build with every read and change as it's written
// (purrc_repeated_reads_random_same). Nobody has read the game: one that grows without end stops at a memory it's never
// near, some 20 MB for both worlds, and repeated_reads_random.mjs stops one that takes too long.
#define MOST_MEMORY ((size_t)1 << 30)

static purr_world world, threaded;
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1);
    work(context, 0);
}

PURR_TEST(a_random_game_is_one_world_on_any_threads)
{
    PURR_CHECK(purr_test_limit_memory(MOST_MEMORY));
    const purr_jobs pool = {.threads = 8u, .run = second_first};
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_init(&threaded, 1.0f / 30.0f);
    uint64_t last = 0;
    int moved = 0;
    for (int i = 0; i < 8; i++) {
        purr_world_tick(&world);
        purr_world_tick_on(&threaded, &pool);
        const uint64_t hash = purr_world_hash(&world);
        printf("randomreads %d %016" PRIx64 "\n", i, hash);
        PURR_CHECK(hash == purr_world_hash(&threaded));
        moved += hash != last;
        last = hash;
    }
    PURR_CHECK(moved == 8);
    PURR_CHECK(rounds > 0);
}
