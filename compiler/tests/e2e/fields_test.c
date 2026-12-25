// Systems that touch different fields of one component or singleton run at
// the same time (fields.purr), with one thread's world tick by tick: written
// in place, and beside a snapshot of the tick before, where each lane a system
// writes is a page of its own that takes the old one's place.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_FIELDS_THREADS
#include "purr/platform.h"
#endif

// A pool that's one thread saying it has eight: a round runs its work as
// thread 1 first, which takes every task there is, and then as the caller's.
// The same every time; the platform's pool, below, runs them at once.
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1);
    work(context, 0);
}

static bool same_tally(const purr_world *a, const purr_world *b)
{
    return memcmp(&a->Tally, &b->Tally, sizeof a->Tally) == 0;
}

// One thread against `jobs`, twelve ticks; with `beside`, each world keeps a
// snapshot of the tick before, so every page a tick writes is shared as it starts
static void compare(const purr_jobs *jobs, const bool beside)
{
    static purr_world one, many, one_was, many_was;
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int i = 0; i < 12; i++) {
        if (beside) {
            purr_world_copy(&one_was, &one);
            purr_world_copy(&many_was, &many);
        }
        const uint64_t before = purr_world_hash(&one);
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        PURR_CHECK(same_tally(&one, &many));
        if (beside) {
            PURR_CHECK(purr_world_hash(&one_was) == before && purr_world_hash(&many_was) == before);
            purr_world_free(&one_was);
            purr_world_free(&many_was);
        }
    }
    PURR_CHECK(one.Tally.heats != 0 && one.Tally.wears > 30000 && one.Tally.farthest > 60.0f && one.Tally.scouts > 0);
    PURR_CHECK(one.Tally.sides.at[0] > 0 && one.Tally.sides.at[1] > 0);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(fields_on_threads_are_one_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    compare(&fake, false);
    PURR_CHECK(rounds >= 12u); // Every tick was worth threads
    compare(&fake, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

#ifdef PURR_FIELDS_THREADS
PURR_TEST(fields_on_the_pool_are_one_threads)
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
