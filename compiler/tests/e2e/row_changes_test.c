// Plain foreach loops over a query's rows whose steps change entities (they
// add, remove, destroy, parent and spawn, and use what they spawned) and
// whose rows a `break` can end (row_changes.purr) give what they gave before
// any such loop went to threads: the world's hash after every tick is the one
// the compiler gave then, on one thread, on a pool that takes every task on
// its second thread, on the platform's pool, and when ticks are run again
// after a rollback. And the loops do go to a pool: the one that counts its
// rounds is asked for hundreds in eight ticks, where the compiler before
// asked for none. A loop a `break` can end is a search (purr/jobs.h,
// purr_loop_search): FindEdge's turns end in its rows in order, at their
// last row, at its first window's first row, in that window, in the one
// after, and nowhere.

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_ROW_CHANGES_THREADS
#include "purr/platform.h"
#endif

#define TICKS 8

// The world's hash after each tick, from the compiler as it was before a
// loop whose steps change entities, or which a `break` can end, could go to
// threads (dev at 8ab5af0, which has every piece but that one: every loop
// here runs in order there), on one thread. The same on the web. The
// fixture as it was before its loops that spawn through a Prefab value,
// change through an Entity<T> and send what only local code hears gives, by
// that compiler, the hashes pinned from 2e2ef72. (FindEdge's rows and turns
// are as a search needs them since: by that compiler again, nothing but what
// its turns fold and send moved. A tag that a function gives has no place in the
// rows of what it can't reach since, and the hash is over the rows: what every
// entity has after each tick is the same as by that compiler. Nor has what a loop
// over a query's rows gives in those of what the query doesn't ask for, since 2027-01-01.)
static const uint64_t pinned[TICKS] = {
    UINT64_C(0xd1d97d86c62d0f5c), UINT64_C(0x58aebcfa5466ded2), UINT64_C(0x39e5f957647cdbac), UINT64_C(0x71f0df14ab3522af),
    UINT64_C(0x04e36ba8a5e3d170), UINT64_C(0xd4a5e501473cb2a8), UINT64_C(0xd2e3716cd84c5d10), UINT64_C(0x423757cee4b54d23),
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

static int32_t count(const purr_world *w, const purr_list l)
{
    return purr_list_read_count(&w->heap, l);
}

// The first tick's world is the one the fixture means to make: every kind of change was among the rows, and each
// loop that a `break` ends met the case its name says
static void check_first(const purr_world *w)
{
    // Thousands spawned and kept, each sent to: two thousand eggs, four hundred shots through a function, fifty pods
    PURR_CHECK(w->Made.count == 2000 && count(w, w->Made.eggs) == 2400 && count(w, w->Made.pods) == 50);
    PURR_CHECK(!purr_entity_is_null(w->Made.last) && w->Heard.born > 2400 && count(w, w->Heard.eggs) == 400);
    // A command's call for a hundred-odd rows, and pokes
    PURR_CHECK(w->Heard.levied > 0 && w->Heard.pokes > 20);
    // A break in the loop's first rows, with what the rows before it did and nothing of the rows after
    PURR_CHECK(w->Found.early == 3 && w->Found.earlySeen == 3 && count(w, w->Found.before) == 1);
    // ...one thousands of rows in (the fighters come first, two of every three bodies): the rows to there, and no more
    PURR_CHECK(w->Found.late == 4000 && w->Found.lateSum == INT64_C(1000003) * (INT64_C(5332000) + 4000));
    PURR_CHECK(w->Found.bestId >= 0 && w->Found.bestId < 4000 && w->Found.sent == 28);
    PURR_CHECK(!purr_entity_is_null(w->Found.lastSeen));
    // ...and one no row reaches
    PURR_CHECK(w->Found.never == -1 && w->Found.neverSeen == 6000 && w->Found.any);
    // A switch's breaks ended no loop, and the row that ended it spawned first
    PURR_CHECK(w->Found.switched > 100 && w->Found.spawned == 10 && !purr_entity_is_null(w->Found.who));
    PURR_CHECK(w->Found.edges != 0 && w->Found.nobody == 0);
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
    // The loops kept in order ran, and the light one met thousands of rows
    PURR_CHECK(world.Kept.looped == 101 && world.Kept.called == 101 && world.Kept.returned == 68);
    PURR_CHECK(world.Found.fewSeen > 5000 && world.Made.weighed != 0);
    // A Prefab value named a prefab for 116 rows in three ticks, and changes through an Entity<Tagged> reached bodies
    // and the eggs their own step spawned with a Tagged (what they hold by the compiler before, as the hashes are)
    PURR_CHECK(world.Made.chosen == 116 && world.Made.dared != 0 && world.Made.kin == INT64_C(6735101203122467336));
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

PURR_TEST(row_changes_on_one_thread_are_what_they_were)
{
    run(NULL, false);
    run(NULL, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

PURR_TEST(row_changes_on_a_pool_are_what_they_were)
{
    const purr_jobs two = {.threads = 2u, .run = second_first};
    const purr_jobs eight = {.threads = 8u, .run = second_first};
    rounds = 0;
    run(&two, false);
    // The loops went to the pool, tick after tick: a round for each loop's run in the ticks before Warm puts the
    // tick itself on the threads (the loops that change entities, and a round for each window of a search: one or
    // two for each turn of FindEdge whose row is past its rows in order), where the compiler before had none.
    // 705 natively and 308 on the web, where a search's rows in order are three times as many and a round of a
    // loop's own takes three times the work (SEARCH_ONE and ROUND_WORK in jobs.c). With no search given a window
    // it's 42 natively
    printf("    %u rounds\n", (unsigned)rounds);
#ifdef __wasm__
    PURR_CHECK(rounds >= 200u);
#else
    PURR_CHECK(rounds >= 500u);
#endif
    run(&eight, false);
    run(&two, true);
    run(&eight, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

// What a search remembers of its runs (purr_loop_search.memory: a word of the program's own for each search,
// which only a pool with a clock uses) decides where its rows are cut and no result. Every search here starts
// every run with its word set: to one that has run long 255 times running (so each is lent its threads' call
// after its first run of rows, wherever its rows can make it long), to one that is never to be trusted, and to
// other bits. The hashes are the pinned ones, with the rollbacks.
static const uint64_t poisons[5] = {UINT64_C(0x10ff), UINT64_C(0x0e00), UINT64_MAX, UINT64_C(0x9e3779b97f4a7c15),
                                    UINT64_C(0x00000000000037ff)};

PURR_TEST(row_changes_are_what_they_were_whatever_a_search_remembers)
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

#ifdef PURR_ROW_CHANGES_THREADS
PURR_TEST(row_changes_on_the_platforms_pool_are_what_they_were)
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
