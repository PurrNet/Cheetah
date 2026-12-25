// A per-entity system that spawns, sends and destroys runs its entities'
// order in runs on threads, with one thread's results (ordered_split.purr):
// the same events in the same order, the same entities and the same world,
// tick by tick.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_ORDERED_SPLIT_THREADS
#include "purr/platform.h"
#endif

// A pool that's one thread saying it has eight: a round runs its work as
// thread 1 first, which takes every task there is, and then as the caller's.
// Every run has a queue of its own there, joined after: the same every time,
// so a failure is a failure on any machine. The platform's pool, below, runs
// them at once.
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1);
    work(context, 0);
}

static bool same_ints(const purr_world *a, const purr_list la, const purr_world *b, const purr_list lb)
{
    if (purr_list_count(la) != purr_list_count(lb)) return false;
    for (int32_t i = 0; i < purr_list_count(la); i++) {
        const int32_t *x = purr_list_read(&a->heap, la, i, sizeof(int32_t));
        const int32_t *y = purr_list_read(&b->heap, lb, i, sizeof(int32_t));
        if (!x || !y || *x != *y) return false;
    }
    return true;
}

static bool same_log(const purr_world *a, const purr_world *b)
{
    return same_ints(a, a->Log.fired, b, b->Log.fired) && same_ints(a, a->Log.hit, b, b->Log.hit)
        && same_ints(a, a->Log.speeds, b, b->Log.speeds) && a->Log.rounds == b->Log.rounds; // Speeds by their bits
}

PURR_TEST(ordered_split_runs_queue_what_one_thread_queues)
{
    static purr_world one, eight;
    purr_world_init(&one, 1.0f);
    purr_world_init(&eight, 1.0f);
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    for (int i = 0; i < 6; i++) {
        purr_world_tick(&one);
        purr_world_tick_on(&eight, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&eight));
        PURR_CHECK(same_log(&one, &eight));
    }
    PURR_CHECK(rounds >= 6u); // Every tick was worth threads
    PURR_CHECK(purr_list_count(one.Log.fired) > 4000 && purr_list_count(one.Log.hit) > 3000 && one.Log.rounds > 3000);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&eight);
    purr_world_free(&one);
}

#ifdef PURR_ORDERED_SPLIT_THREADS
PURR_TEST(ordered_split_on_the_pool_matches_one_thread)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world one, many;
    for (int attempt = 0; attempt < 5; attempt++) {
        purr_world_init(&one, 1.0f);
        purr_world_init(&many, 1.0f);
        for (int i = 0; i < 6; i++) {
            purr_world_tick(&one);
            purr_world_tick_on(&many, pool);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
            PURR_CHECK(same_log(&one, &many));
        }
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif
