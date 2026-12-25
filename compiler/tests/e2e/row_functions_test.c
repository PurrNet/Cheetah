// Plain foreach loops over a query's rows in functions a system hands its
// query (row_functions.purr) give what they gave before any such loop went
// to threads: the world's hash after every tick is the one the compiler gave
// then, on one thread, on a pool that takes every task on its second thread,
// on the platform's pool, and when ticks are run again after a rollback. And
// the loops do go to a pool: the one that counts its rounds is asked for
// them tick after tick, where the compiler before asked for none.

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_ROW_FUNCTIONS_THREADS
#include "purr/platform.h"
#endif

#define TICKS 8

// The world's hash after each tick, from the compiler as it was before a
// function's loop could go to threads (commit 5f79631, where every loop here
// ran in order), on one thread, on that tree's pools and on the platform's.
// The same on the web.
static const uint64_t pinned[TICKS] = {
    UINT64_C(0xb43c295f3a8a9411), UINT64_C(0x66bd5d4472a9ac73), UINT64_C(0xf24c35da2eba8cc0), UINT64_C(0xa3bc89bd5831d7af),
    UINT64_C(0x2aa065e555c90c21), UINT64_C(0x541aac578cfc32a7), UINT64_C(0x3f557e160dc6ea0d), UINT64_C(0xbcc20c311fb7f6a9),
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

// The first tick's world is the one the fixture means to make: every function went through its rows and did what
// its kind does, the search found its row a few hundred rows in, at the last row and never, and the loops that
// stay in order gave what they give
static void check_first(const purr_world *w)
{
    PURR_CHECK(w->Tally.total > 17997000 - 6000 * 2000 && w->Tally.through != 0 && w->Tally.above > 1000);
    PURR_CHECK(w->Tally.listed == 286 && w->Tally.ids != 0); // The rows with no Fighter whose id 7 divides: 2, 5, 8, ...
    PURR_CHECK(w->Tally.found == 100 && w->Tally.edge == 5999 && w->Tally.never == -1);
    PURR_CHECK(w->Tally.param == 17997000 && w->Tally.among == w->Tally.listed && w->Tally.method == 3 * 17997000LL);
    // (The four rows come first of them all: a row's place is its key's, which is its Spawn's place in the code
    // before its turn there)
    PURR_CHECK(w->Tally.first == 11 && w->Tally.hatched == 100 && w->Tally.twice == 50);
    // The searches of the four rows, which are the foreach as written: a row found, and none
    PURR_CHECK(w->Tally.rare == 3011 && w->Tally.no_rare == -1);
    // The searches that record ended at the rows they should: row 4600 of them all, three thousand rows in; 1511
    // of the four; none of the four; and then Lay's, the first of the rows with no Fighter from 5990 on
    PURR_CHECK(w->Tally.claimed == (((4600LL * 31 + 1511) * 31 - 1) * 31 + 5990));
    // What the functions sent came, to the entities they sent it to, the spawned ones among them (Hatch's 150
    // and the three a search that ended spawned)
    PURR_CHECK(w->Heard.pokes > 1500 && w->Heard.born == 153 && w->Heard.order != 0);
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

PURR_TEST(row_functions_on_one_thread_are_what_they_were)
{
    run(NULL, false);
    run(NULL, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

PURR_TEST(row_functions_on_a_pool_are_what_they_were)
{
    const purr_jobs two = {.threads = 2u, .run = second_first};
    const purr_jobs eight = {.threads = 8u, .run = second_first};
    rounds = 0;
    run(&two, false);
    // The functions' loops went to the pool, tick after tick: a round for each call's loop in the ticks before
    // Warm puts the tick itself on the threads (Total twice, Above, Ids, Prod three times, Hatch three times and
    // the windows of Find's and Claim's searches of the six thousand: ten and more a tick, where the compiler
    // before had none in any. The searches of the four rows ask for none)
    // (On the web a round is reckoned at three times what it is natively, and fewer of the calls' loops are
    // worth one: 82 rounds natively and 33 on the web, as this was written.)
    printf("    %u rounds\n", (unsigned)rounds);
#ifdef __wasm__
    PURR_CHECK(rounds >= 5u * 4u);
#else
    PURR_CHECK(rounds >= 10u * 4u);
#endif
    run(&eight, false);
    run(&two, true);
    run(&eight, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

// What a search remembers of its runs (purr_loop_search.memory, which only a pool with a clock uses) decides no
// result: Find's and Claim's searches, each form of them, start every run with their word set to one that has
// run long 255 times running, to one never to be trusted, and to other bits (row_changes_test.c has the same).
// A function's search is called several times a tick, with six thousand rows and with four: one word for them all.
static const uint64_t poisons[5] = {UINT64_C(0x10ff), UINT64_C(0x0e00), UINT64_MAX, UINT64_C(0x9e3779b97f4a7c15),
                                    UINT64_C(0x00000000000037ff)};

PURR_TEST(row_functions_are_what_they_were_whatever_a_search_remembers)
{
    const purr_jobs timed = {.threads = 2u, .run = second_first, .timed = true};
    for (int i = 0; i < 5; i++) {
        purr_loop_memory_poison(true, poisons[i]);
        rounds = 0;
        run(&timed, i < 2);
        printf("    remembering %016" PRIx64 ": %u rounds\n", poisons[i], (unsigned)rounds);
    }
    purr_loop_memory_poison(false, 0u);
    run(&timed, false); // ...and with whatever those runs left remembered
    PURR_CHECK(purr_scratch_mark() == 0);
}

#ifdef PURR_ROW_FUNCTIONS_THREADS
PURR_TEST(row_functions_on_the_platforms_pool_are_what_they_were)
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
    // ...and whatever its searches remember, as above
    for (int i = 0; i < 5; i++) {
        purr_loop_memory_poison(true, poisons[i]);
        run(pool, i < 2);
    }
    purr_loop_memory_poison(false, 0u);
    run(pool, true);
}
#endif
