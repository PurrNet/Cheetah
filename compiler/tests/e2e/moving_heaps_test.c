// Systems whose rows go to threads because of what purrc learns last (moving_heaps.purr) have each run's blocks in
// a heap of its own, as every system in runs does: the world is one thread's, tick by tick.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_MOVING_HEAPS_THREADS
#include "purr/platform.h"
#endif

#define TICKS 30

// A pool that's one thread saying it has eight: a round runs its work as
// thread 1 first, which takes every task there is, and then as the caller's.
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1);
    work(context, 0);
}

static bool same_bytes(const purr_world *a, const purr_world *b)
{
    const uint32_t na = purr_world_pack(a, NULL, 0), nb = purr_world_pack(b, NULL, 0);
    uint8_t *x = malloc(na), *y = malloc(nb);
    const bool same = x && y && na && na == nb && purr_world_pack(a, x, na) == na && purr_world_pack(b, y, nb) == nb
        && memcmp(x, y, na) == 0;
    free(x);
    free(y);
    return same;
}

// How many of an owner's runs' heaps have handed anything out, past the first
static uint32_t runs_used(purr_world *w, const uint32_t where)
{
    uint32_t used = 0;
    for (uint32_t run = 1; run < PURR_HEAP_RUNS; run++) {
        used += purr_heaps_of(&w->heap, where >> PURR_WHERE_HEAP_SHIFT | run << PURR_HEAP_ID_BITS)->most != 0;
    }
    return used;
}

// On one thread too: the runs are the entities', not the threads'
PURR_TEST(moving_heaps_every_owner_has_a_heap_a_run)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 8; i++) purr_world_tick(&world);
    PURR_CHECK(runs_used(&world, PURR_WHERE_Walker) == PURR_HEAP_RUNS - 1u);
    PURR_CHECK(runs_used(&world, PURR_WHERE_Digger) == PURR_HEAP_RUNS - 1u);
    PURR_CHECK(runs_used(&world, PURR_WHERE_Counter) == PURR_HEAP_RUNS - 1u);
    PURR_CHECK(runs_used(&world, PURR_WHERE_Rider) == PURR_HEAP_RUNS - 1u);
    PURR_CHECK(runs_used(&world, PURR_WHERE_Hunter) == PURR_HEAP_RUNS - 1u);
    PURR_CHECK(runs_used(&world, PURR_WHERE_Crier) > 0 && runs_used(&world, PURR_WHERE_Cried) > 0);
    PURR_CHECK(world.Tally.heard > 0 && !purr_heaps_pending(&world.heap));
    purr_world_free(&world);
}

// Ticks on `jobs` against ticks on one thread
static void are_one_threads(const purr_jobs *jobs)
{
    static purr_world one, many, kept;
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&kept, &many); // Its pages are shared every tick, as a session's are
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        PURR_CHECK(same_bytes(&one, &many));
    }
    purr_world_free(&kept);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(moving_heaps_on_threads_are_one_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    are_one_threads(&fake);
    PURR_CHECK(rounds >= (uint32_t)TICKS); // Every tick went to threads (PURR_TEST_PARALLEL_WORK)
}

#ifdef PURR_MOVING_HEAPS_THREADS
PURR_TEST(moving_heaps_on_the_pool_are_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 5; attempt++) are_one_threads(pool);
}
#endif
