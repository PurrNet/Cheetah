// A row's cause is worked out only where the row's code may take one
// (row_cause.purr): the world's hash after every tick is the one the compiler
// gave when every row of every loop, every entity of every system and every
// handler had its cause worked out, on one thread, on a pool that takes every
// task on its second thread, on the platform's pool, and when ticks are run
// again after a rollback. Were a cause left out where code takes one, that
// code would take the cause of the code around it (a loop's step) and make
// other identities: other entities, and events in another order.

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_ROW_CAUSE_THREADS
#include "purr/platform.h"
#endif

#define TICKS 8

// The world's hash after each tick, from the compiler as it was before any
// cause was left out (commit ae4004e), on one thread, on that tree's pools
// and on the platform's. The same on the web.
// The last five moved on 2026-12-05, when a copied function's places were
// numbered on from its caller's at each call (copied_sites.purr): the four
// Shots that Echoed spawns come down from pokes sent by copied code (three
// from Loud's own place, one from the block's in a row of Around's loop),
// and have other identities. Every other entity, what's heard and its order
// are what they were. These five are what that compiler gives when every
// cause is worked out (causal_inside made to answer yes always, in a
// scratch tree: the same worlds, every entity of every tick).
// (Moved on 2027-01-01: what a loop over a query's rows gives has no place since in
// the rows of what the query doesn't ask for, and the hash is over the rows. What
// every entity has after each tick is the same as by the compiler before.)
static const uint64_t pinned[TICKS] = {
    UINT64_C(0x2391842e3c194d84), UINT64_C(0xbc3c211a45ac9992), UINT64_C(0xf92da47e7db169df), UINT64_C(0x2028b74e6c40bf88),
    UINT64_C(0x9af41a2103d087e2), UINT64_C(0x26e44cb13d7c18a0), UINT64_C(0xc2e07f8137337bad), UINT64_C(0x2728d74b558130ab),
};

// A pool that's one thread saying it has more: a round runs its work as
// thread 1 first, which takes every task there is, and then as the caller's.
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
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

// The fixture does what it means to: every way of taking a cause made its
// identities, and what was sent came
static void check_last(const purr_world *w)
{
    if (!(w->Heard.pokes == 740 && w->Heard.born == 44 && w->Heard.echoes == 15)) {
        printf("    pokes %d born %d echoes %d\n", (int)w->Heard.pokes, (int)w->Heard.born, (int)w->Heard.echoes);
    }
    // The ids' total, folded once a tick; the spawns of Spawns, Sparks' prefab,
    // Calls' Lay, Hatch and Echoed, each sent to as it was made but the prefab's
    PURR_CHECK(w->Tally.sum != 0 && w->Tally.pure != 0 && w->Tally.nested != 0 && w->Tally.blocks != 0 && w->Tally.loud != 0);
    PURR_CHECK(w->Heard.pokes == 740 && w->Heard.born == 44 && w->Heard.echoes == 15);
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
        if (i == 1) PURR_CHECK(world.Tally.sum == 239 * 240 / 2); // (The rows are spawned in the first tick, and are there from the second)
        if (back) {
            purr_world_copy(&again, &was);
            tick(&again, jobs);
            check_hash(&again, i);
            purr_world_free(&again);
            purr_world_free(&was);
            if (i == 2) purr_world_copy(&third, &world);
        }
    }
    check_last(&world);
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

PURR_TEST(row_causes_on_one_thread_are_what_they_were)
{
    run(NULL, false);
    run(NULL, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

PURR_TEST(row_causes_on_a_pool_are_what_they_were)
{
    const purr_jobs two = {.threads = 2u, .run = second_first};
    const purr_jobs eight = {.threads = 8u, .run = second_first};
    run(&two, false);
    run(&eight, false);
    run(&two, true);
    run(&eight, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

#ifdef PURR_ROW_CAUSE_THREADS
PURR_TEST(row_causes_on_the_platforms_pool_are_what_they_were)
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
