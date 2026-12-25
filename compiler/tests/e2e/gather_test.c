// A per-entity system that only adds to its singletons runs its rows on
// threads and what they'd change from a log, in the rows' order
// (gather.purr): the singletons' bytes, their lists and text, and the world's
// hash are one thread's, tick by tick.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_GATHER_THREADS
#include "purr/platform.h"
#endif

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

static bool same_list(const purr_world *a, const purr_list la, const purr_world *b, const purr_list lb, const uint32_t size)
{
    if (purr_list_count(la) != purr_list_count(lb)) return false;
    for (int32_t i = 0; i < purr_list_count(la); i++) {
        const void *x = purr_list_read(&a->heap, la, i, size);
        const void *y = purr_list_read(&b->heap, lb, i, size);
        if (!x || !y || memcmp(x, y, size) != 0) return false;
    }
    return true;
}

// The singletons as bytes (their handles too: the heaps handed out the same blocks), and what the lists hold
static bool same_values(const purr_world *a, const purr_world *b)
{
    return memcmp(&a->Crowd, &b->Crowd, sizeof a->Crowd) == 0 && memcmp(&a->Scenery, &b->Scenery, sizeof a->Scenery) == 0
        && memcmp(&a->Flat, &b->Flat, sizeof a->Flat) == 0
        && same_list(a, a->Crowd.spots, b, b->Crowd.spots, sizeof(Spot))
        && same_list(a, a->Crowd.names, b, b->Crowd.names, sizeof(purr_text))
        && same_list(a, a->Scenery.kept, b, b->Scenery.kept, sizeof(int32_t))
        && same_list(a, a->Log.seen, b, b->Log.seen, sizeof(int32_t));
}

static void compare(const purr_jobs *jobs, const bool beside)
{
    static purr_world one, many, one_was, many_was;
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int i = 0; i < 8; i++) {
        if (beside) {
            purr_world_copy(&one_was, &one);
            purr_world_copy(&many_was, &many);
        }
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        PURR_CHECK(same_values(&one, &many));
        if (beside) {
            purr_world_free(&one_was);
            purr_world_free(&many_was);
        }
    }
    PURR_CHECK(purr_list_count(one.Crowd.spots) > 1800 && purr_list_count(one.Crowd.names) > 15 && one.Crowd.total != 0.0f);
    PURR_CHECK(one.Crowd.standing.at[0] > 900 && one.Crowd.standing.at[1] > 900 && one.Scenery.men > 2000);
    PURR_CHECK(purr_list_count(one.Scenery.kept) > 10 && one.Flat.count > 3000 && purr_list_count(one.Log.seen) > 100);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(gather_on_threads_is_one_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    compare(&fake, false);
    PURR_CHECK(rounds >= 8u); // Every tick was worth threads
    compare(&fake, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

#ifdef PURR_GATHER_THREADS
PURR_TEST(gather_on_the_pool_is_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 4; attempt++) {
        compare(pool, false);
        compare(pool, true);
    }
}
#endif
