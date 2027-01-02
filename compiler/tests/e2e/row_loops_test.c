// Plain foreach loops over a query's rows give what they gave before any of
// them went to threads (row_loops.purr): the world's hash after every tick is
// the one the compiler gave then, on one thread, on a pool that takes every
// task on its second thread, on the platform's pool, and when ticks are run
// again after a rollback. And the loops that can go to a pool do: the pool
// that counts its rounds is asked for many more than the ticks' own.

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_ROW_LOOPS_THREADS
#include "purr/platform.h"
#endif

#define TICKS 8

// The world's hash after each tick, from the compiler as it was before a
// plain loop could go to threads (commit 088ffa7), on one thread. The same on
// the web.
// (Moved on 2027-01-01: what a loop over a query's rows gives has no place since in
// the rows of what the query doesn't ask for, and the hash is over the rows. What
// every entity has after each tick is the same as by the compiler before.)
static const uint64_t pinned[TICKS] = {
    UINT64_C(0x542ac6c9869a277a), UINT64_C(0x7e33bc027e042601), UINT64_C(0xad09776801214207), UINT64_C(0x0689d10f59578fae),
    UINT64_C(0x5c7d6b0c5109df2c), UINT64_C(0x2fd65a77c0b7279b), UINT64_C(0x9f512cd4a8b82663), UINT64_C(0xdb68901dcc6c8c3f),
};

// A pool that's one thread saying it has more: a round runs its work as
// thread 1 first, which takes every task there is, and then as the caller's.
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1);
    work(context, 0);
}

static void tick(purr_world *w, const purr_jobs *jobs)
{
    if (jobs) purr_world_tick_on(w, jobs);
    else purr_world_tick(w);
}

static void check_hash(const purr_world *w, const int i)
{
    const uint64_t hash = purr_world_hash(w);
    if (hash != pinned[i]) printf("    tick %d: hash 0x%016" PRIx64 ", pinned 0x%016" PRIx64 "\n", i + 1, hash, pinned[i]);
    PURR_CHECK(hash == pinned[i]);
}

// A world's own lists, read from outside it: whichever world this thread ran last
static int32_t count(const purr_world *w, const purr_list l)
{
    return purr_list_read_count(&w->heap, l);
}

static int32_t at(const purr_world *w, const purr_list l, const int32_t i)
{
    const int32_t *v = purr_list_read(&w->heap, l, i, sizeof(int32_t));
    return v ? *v : -1;
}

// What the first tick's Shout sends (Time.tick is 0 then), in its rows'
// order: the fighters (i % 3 != 2) that aren't benched (i % 5 != 0), past its guard
static bool shouted(const int32_t i)
{
    return i % 3 != 2 && i % 5 != 0 && i % 7 != 3 && i <= 5900;
}

// The loops went through thousands of rows, and the first tick's events came in the rows' order
static void check_first(const purr_world *w)
{
    int32_t n = 0;
    bool same = true;
    for (int32_t i = 0; i < 6000; i++) {
        if (!shouted(i)) continue;
        same &= at(w, w->Log.heard, n) == i;
        n++;
    }
    PURR_CHECK(n > 2500 && count(w, w->Log.heard) == n && same);
    PURR_CHECK(count(w, w->Log.struck) >= n && at(w, w->Log.struck, 0) == 1 * 1000);
    PURR_CHECK(count(w, w->Log.many) > 5000 && count(w, w->Log.pairs) > 3000);
    PURR_CHECK(count(w, w->Log.friends) > 1000 && count(w, w->Log.nested) > 500);
    PURR_CHECK(count(w, w->Log.rolled) > 3000 && count(w, w->Log.early) > 1000);
    PURR_CHECK(count(w, w->Log.wide) > 5000 && w->Totals.count > 3000 && w->Totals.mass != 0.0f);
    PURR_CHECK(count(w, w->Log.crafted) > 1000 && count(w, w->Log.rounds) > 1000 && count(w, w->Log.old) > 500);
}

// Every tick's world is the pinned one; with `back`, each tick is also run again from a copy of the world before
// it, and the ticks after the third again from a copy of the world then
static void run(const purr_jobs *jobs, const bool back)
{
    static purr_world world, was, again, third;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < TICKS; i++) {
        if (back) purr_world_copy(&was, &world);
        tick(&world, jobs);
        check_hash(&world, i);
        if (i == 0) check_first(&world);
        if (back) {
            purr_world_copy(&again, &was);
            tick(&again, jobs);
            check_hash(&again, i);
            purr_world_free(&again);
            purr_world_free(&was);
            if (i == 2) purr_world_copy(&third, &world);
        }
    }
    PURR_CHECK(world.Totals.born > 100); // Rows came and went
    PURR_CHECK(count(&world, world.Log.swept) > 2000 && count(&world, world.Log.pinged) > 2000);
    if (back) {
        purr_world_copy(&world, &third);
        check_hash(&world, 2);
        for (int i = 3; i < TICKS; i++) {
            tick(&world, jobs);
            check_hash(&world, i);
        }
        purr_world_free(&third);
    }
    purr_world_free(&world);
}

PURR_TEST(row_loops_on_one_thread_are_what_they_were)
{
    run(NULL, false);
    run(NULL, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

PURR_TEST(row_loops_on_a_pool_are_what_they_were)
{
    const purr_jobs two = {.threads = 2u, .run = second_first};
    const purr_jobs eight = {.threads = 8u, .run = second_first};
    rounds = 0;
    run(&two, false);
    // The loops went to the pool, tick after tick: without them it's asked only for the ticks Warm puts on threads
    printf("    %u rounds\n", (unsigned)rounds);
    PURR_CHECK(rounds > 2u * TICKS);
    run(&eight, false);
    run(&two, true);
    run(&eight, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

#ifdef PURR_ROW_LOOPS_THREADS
PURR_TEST(row_loops_on_the_platforms_pool_are_what_they_were)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 4; attempt++) {
        run(pool, false);
        run(pool, true);
    }
}
#endif
