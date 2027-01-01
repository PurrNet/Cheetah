// Plain foreach loops over a query's rows whose steps change what's around
// them, in the forms their rows' values are put together by after
// (row_folds.purr), give what they gave before any such loop went to threads:
// the world's hash after every tick is the one the compiler gave then, on one
// thread, on a pool that takes every task on its second thread, on the
// platform's pool, and when ticks are run again after a rollback. And the
// loops do go to a pool: the one that counts its rounds is asked for
// thirty-three or more in eight ticks (sixty-three as this is written),
// where the compiler before asked for three.

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_ROW_FOLDS_THREADS
#include "purr/platform.h"
#endif

#define TICKS 8

// The world's hash after each tick, from the compiler as it was before a
// loop that changes what's around it could go to threads (commit 37b9a0d,
// where every loop here ran in order), on one thread. The same on the web.
// (Moved on 2027-01-01: what a loop over a query's rows gives has no place since in
// the rows of what the query doesn't ask for, and the hash is over the rows. What
// every entity has after each tick is the same as by the compiler before.)
static const uint64_t pinned[TICKS] = {
    UINT64_C(0x37c205169bac7174), UINT64_C(0x3c7819efb33ed84f), UINT64_C(0xc57c701466b1985d), UINT64_C(0x5eb7bbf1a5fdd21e),
    UINT64_C(0x503a844760ac5f14), UINT64_C(0x2de0edee647352ef), UINT64_C(0xd4b081c17c5b2c25), UINT64_C(0x2eb02d2e5f758b50),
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

static uint32_t bits(const float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}

static int32_t count(const purr_world *w, const purr_list l)
{
    return purr_list_read_count(&w->heap, l);
}

// The first tick's world is the one the fixture means to make: every kind of key was among the rows, and each
// form met the case that tells it from a simpler one
static void check_first(const purr_world *w)
{
    // Totals went through thousands of rows, wrapped, and a field changed where it is was
    PURR_CHECK(w->Sums.count < -6000 && w->Sums.product != 0 && (w->Sums.product & 1) && w->Sums.direct > 6000);
    PURR_CHECK(w->Sums.probed > 1000 && w->Sums.rounds != 0 && w->Sums.twice != 1);
    // Bools: one that some row set, and one none did
    PURR_CHECK(w->Flags.any && w->Flags.hit && !w->Flags.never);
    // A least among NaN: the rows' own least, and an infinity for the greatest
    PURR_CHECK(w->Least.lowest == -(1.0f / 0.0f) && w->Least.highest == 1.0f / 0.0f);
    PURR_CHECK(w->Least.zeroLow == 0.0f && w->Least.zeroHigh == 0.0f);
    // Zeros of both signs: the last one's bits where the variable comes first, the first one's where the value does
    PURR_CHECK(bits(w->Least.zeroLow) == 0x80000000u && bits(w->Least.zeroHigh) == 0u); // Row 5999's -0, row 0's 0
    // A NaN the rows offer nothing but NaN to: the value first, the last row's bits; the variable first, its own;
    // and one no row offered anything, its own
    PURR_CHECK((bits(w->Least.onlyNan) & 0xffff0000u) == 0x7fc10000u && bits(w->Least.keptNan) == 0x7fc0cafeu);
    PURR_CHECK(bits(w->Least.untouched) == 0x7fc0d00du && w->Least.fromNan == 1.0f / 0.0f);
    // The best row: one found, one a NaN that nothing beats, the infinities' last
    PURR_CHECK(w->Best.whoId >= 0 && w->Best.nearest == -60.0f && bits(w->Best.never) == 0x7fc0abcdu);
    PURR_CHECK(purr_entity_is_null(w->Best.neverWho) && w->Best.strongest == 2 && w->Best.infiniteId % 97 == 11
               && w->Best.lastId % 97 == 12 && w->Best.open == 1.0f / 0.0f && w->Best.openId == -1);
    // The last value set
    PURR_CHECK(w->Last.last >= 0 && w->Last.set && w->Last.probe.seen % 600 == 3 && !purr_entity_is_null(w->Last.probe.pick.who));
    // Lists: thousands, in the rows' order
    PURR_CHECK(count(w, w->Collected.ids) == 3000 && count(w, w->Collected.near) > 100 && count(w, w->Collected.picks) == 120);
    PURR_CHECK(count(w, w->Collected.direct) == count(w, w->Collected.near) && count(w, w->Collected.keys) == 1 + 2 * 99);
    PURR_CHECK(w->Mixed.count > 1000 && count(w, w->Mixed.seen) > 30);
    // The loops that stay in order did what makes their rows' order matter: a total was halved on some rows and
    // not on others, set back on some, a test ran until a row passed and not after, text and a list's tail were kept
    PURR_CHECK(w->Kept.halved > 10 && w->Kept.halved < 1400 && w->Kept.reset > 0 && w->Kept.reset < 1400);
    PURR_CHECK(w->Kept.tries >= 1 && w->Kept.tries < 1400 && w->Kept.bumps > 1 && w->Kept.bumps < 1400);
    PURR_CHECK(w->Kept.named > 10 && w->Kept.tailed > 1000003 && w->Kept.spot.id > 0 && w->Kept.half < 2.0f);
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
    PURR_CHECK(count(&world, world.Mixed.heard) > 100); // What the rows sent came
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

PURR_TEST(row_folds_on_one_thread_are_what_they_were)
{
    run(NULL, false);
    run(NULL, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

PURR_TEST(row_folds_on_a_pool_are_what_they_were)
{
    const purr_jobs two = {.threads = 2u, .run = second_first};
    const purr_jobs eight = {.threads = 8u, .run = second_first};
    rounds = 0;
    run(&two, false);
    // The loops went to the pool, tick after tick: a round for each loop's run in the ticks before Warm puts the
    // tick itself on the threads, where the compiler before had three rounds in all
    printf("    %u rounds\n", (unsigned)rounds);
    PURR_CHECK(rounds >= 11u * 3u);
    run(&eight, false);
    run(&two, true);
    run(&eight, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

#ifdef PURR_ROW_FOLDS_THREADS
PURR_TEST(row_folds_on_the_platforms_pool_are_what_they_were)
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
