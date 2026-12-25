#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_SPAWNED_THREADS
#include "purr/platform.h"
#endif

// Spawned on threads: spawned_threads.purr says what it does.

#ifdef PURR_SPAWNED_THREADS
// The platform's pool, its rounds counted: a test whose ticks never went to the threads fails
typedef struct counted_jobs {
    const purr_jobs *pool;
    uint32_t runs;
} counted_jobs;

static void counted_run(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    counted_jobs *counted = self;
    counted->runs++;
    counted->pool->run(counted->pool->self, work, context);
}

// The shards' Spawned, in the order their ids went into the list, are one thread's: the worlds' hashes hold the list
PURR_TEST(spawned_threads_send_in_the_order_one_thread_does)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2) {
        printf("    one core: nothing to compare\n");
        return;
    }
    counted_jobs counted = {.pool = pool};
    const purr_jobs jobs = {.self = &counted, .threads = pool->threads, .run = counted_run};
    static purr_world one, many;
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int t = 0; t < 6; t++) {
        purr_world_tick(&one);
        purr_world_tick_on(&many, &jobs);
        if (purr_world_hash(&one) != purr_world_hash(&many)) printf("    %u threads differ at tick %d\n", pool->threads, t);
        PURR_REQUIRE(purr_world_hash(&one) == purr_world_hash(&many));
    }
    PURR_CHECK(counted.runs > 0);
    PURR_CHECK(one.Log.count == many.Log.count && many.Log.count > 256);
    purr_world_free(&one);
    purr_world_free(&many);
}
#endif

// One thread: every shard's Spawned ran once
PURR_TEST(spawned_threads_once_each)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    for (int t = 0; t < 6; t++) purr_world_tick(&w);
    PURR_CHECK(w.Log.count == purr_list_count(w.Log.order) && w.Log.count > 256);
    PURR_CHECK(w.Log.count % 256 == 0);
    purr_world_free(&w);
}
