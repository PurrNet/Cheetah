// Systems that spawn prefabs whose entities have objects, below their roots too, give what one thread does
// (objects_spawn_threads.purr).

#include <stdio.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_OBJECTS_THREADS
#include "purr/platform.h"
#endif

// A pool that's one thread saying it has eight: the second takes every task there is, and then the caller
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    purr_store *const stores = purr_active_stores;
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];
    purr_stores_use(NULL); // What another thread has before it's handed anything
    purr_text_use(NULL, NULL);
    const purr_jobs *const were = purr_loops_enter(NULL);
    work(context, 1);
    purr_loops_leave(were);
    purr_stores_use(stores);
    purr_text_use(match, local);
    work(context, 0);
}

enum { TICKS = 40 };

static void compare(const purr_jobs *jobs)
{
    static purr_world one, many;
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    bool same = true;
    for (int t = 1; t <= TICKS && same; t++) {
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        same = purr_world_hash(&one) == purr_world_hash(&many) && one.Match.bags == many.Match.bags && one.Match.sum == many.Match.sum;
        if (!same) printf("    tick %d: %d bags and %d, not %d and %d\n", t, many.Match.bags, many.Match.sum, one.Match.bags, one.Match.sum);
    }
    PURR_CHECK(same);
    PURR_CHECK(one.Match.bags > 1000);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(prefabs_spawned_on_threads_are_one_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    compare(&fake);
    PURR_CHECK(rounds >= TICKS); // Every tick was worth threads
    PURR_CHECK(purr_scratch_mark() == 0);
}

#ifdef PURR_OBJECTS_THREADS
PURR_TEST(prefabs_spawned_on_the_pool_are_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 6; attempt++) compare(pool);
}
#endif
