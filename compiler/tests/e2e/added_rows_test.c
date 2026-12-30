// Loops whose steps ask for what they have just added to their row's entity (added_rows.purr): the same on one thread, on
// a pool that takes every task on its second thread, on the platform's pool, and when a tick is run again.

#include <stdio.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_ADDED_ROWS_THREADS
#include "purr/platform.h"
#endif

#define UNITS 6000
#define NUMBERS (UNITS * (UNITS - 1) / 2) // The units' numbers, added up

// A pool that's one thread saying it has more: a round runs its work as thread 1 first, which takes every task there
// is, and then as the caller's. `self` counts the rounds
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    ++*(uint32_t *)self;
    work(context, 1);
    work(context, 0);
}

static void check(const purr_world *w, const int ticks)
{
    PURR_CHECK(w->Board.given == UNITS); // Only in the first tick: from the second on each has a row with one
    PURR_CHECK(w->Board.power == ticks * NUMBERS);
    PURR_CHECK(w->Board.left == ticks * NUMBERS + UNITS * (ticks * (ticks + 1) / 2));
    PURR_CHECK(w->Board.gone == ticks * (UNITS / 2));
    PURR_CHECK(w->Board.others > 0 && w->Board.others < UNITS && w->Board.after == UNITS);
}

static void same_on(const purr_jobs *jobs)
{
    static purr_world one, many, again;
    purr_world_init(&one, 0.1f);
    purr_world_init(&many, 0.1f);
    purr_world_init(&again, 0.1f);
    for (int i = 0; i < 4; i++) {
        purr_world_copy(&again, &many);
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        purr_world_tick_on(&again, jobs);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many) && purr_world_hash(&one) == purr_world_hash(&again));
        check(&one, i + 1);
        check(&many, i + 1);
    }
    purr_world_free(&again);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(rows_find_what_they_added_on_a_second_thread)
{
    uint32_t rounds = 0;
    const purr_jobs jobs = {.threads = 2, .run = second_first, .self = &rounds};
    same_on(&jobs);
#ifndef __wasm__ // The web's ticks need more work before they take threads
    PURR_CHECK(rounds > 0);
#endif
}

#ifdef PURR_ADDED_ROWS_THREADS
PURR_TEST(rows_find_what_they_added_on_the_pool)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 4; attempt++) same_on(pool);
}
#endif
