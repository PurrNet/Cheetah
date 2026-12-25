#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

#ifdef PURR_PURE_THREADS
#include "purr/platform.h"
#endif

// pure_calls.purr, built as it is (PURETEST_MERGED: repeated pure calls are one, cached functions remember) and
// with neither: each build prints what its world and its view came to, tick by tick, as `purecalls` lines, which
// purrc_pure_calls_same compares. Each also checks itself: the values a call's own copy of a remembered list
// must give, a snapshot rolled back to, threads against one thread, and what the tables counted.

#define TICKS 48

static purr_world world;
static purr_world snapshot;
static purr_local local;
static purr_views views;

static void frame(void)
{
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

#ifdef PURETEST_MERGED
static void counts(uint64_t *hits, uint64_t *misses, uint64_t *dropped)
{
    purr_cached_counts(hits, misses, dropped);
}
#endif

PURR_TEST(merged_and_cached_calls_give_what_the_code_gives)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    uint64_t at[TICKS] = {0};
    for (int t = 0; t < TICKS; t++) {
        purr_world_tick(&world);
        frame();
        at[t] = purr_world_hash(&world);
        const Totals *totals = &world.Totals;
        printf("purecalls %d %016" PRIx64 " %.9g %.9g %.9g %d %d %d %.9g %d %.9g %d %.9g %d %.9g\n", t, at[t], (double)totals->boxes,
               (double)totals->winds, (double)totals->halves, totals->listed, totals->labels, totals->rolled, (double)totals->kept,
               totals->tried, (double)totals->tails, totals->many, (double)local.Drawn.boxes, local.Drawn.rows, (double)local.Drawn.once);
        // A call's own copy of a list a cached function made: adding to one leaves the next call's as it was made
        PURR_CHECK(totals->listed == 605);
        // ...and of a struct with text and a list: the heaviest part's five corners, its name, and the cleared copy
        PURR_CHECK(totals->kept == 55.0f);
        PURR_CHECK(totals->tried == 58); // Five parts' weights, and two that fail
        PURR_CHECK(local.Drawn.rows == 1536);
        if (t == 20) purr_world_copy(&snapshot, &world);
    }
#ifdef PURETEST_MERGED
    uint64_t hits, misses, dropped;
    counts(&hits, &misses, &dropped);
    printf("    cached: %" PRIu64 " found, %" PRIu64 " run, %" PRIu64 " let go\n", hits, misses, dropped);
    PURR_CHECK(hits > misses);  // Most calls find their result
    PURR_CHECK(misses > 0);
    PURR_CHECK(dropped > 0);    // 700 arguments a tick are more than a function keeps
#endif
    // Back to tick 20, and on again: what the tables kept of later ticks is still right for these
    purr_world_copy(&world, &snapshot);
    for (int t = 21; t < TICKS; t++) {
        purr_world_tick(&world);
        if (purr_world_hash(&world) != at[t]) printf("    differs after rolling back, at tick %d\n", t);
        PURR_REQUIRE(purr_world_hash(&world) == at[t]);
    }
    // A world carried as bytes, and a copy: neither has anything of the tables, and both go on the same
    purr_world copy = {0};
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, size) == size);
    purr_world unpacked = {0};
    PURR_REQUIRE(purr_world_unpack(&unpacked, bytes, size));
    purr_world_tick(&copy);
    purr_world_tick(&unpacked);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&unpacked) == purr_world_hash(&world));
    free(bytes);
#ifdef PURR_HAS_CACHED
    // Let go of, as before a reload: nothing is remembered, and the next ticks are what they'd have been
    purr_cached_free();
    uint64_t found, run, gone;
    purr_cached_counts(&found, &run, &gone);
    PURR_CHECK(found == 0 && run == 0 && gone == 0);
    purr_world_tick(&copy);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    purr_cached_counts(&found, &run, &gone);
    PURR_CHECK(run > 0);
#endif
    purr_world_free(&unpacked);
    purr_world_free(&copy);
    purr_world_free(&snapshot);
    purr_local_free(&local);
    purr_world_free(&world);
}

// Two worlds of one program share the tables: each one's results are its own arguments', whichever asked first
PURR_TEST(two_worlds_share_what_is_remembered)
{
    purr_world other = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&other, 1.0f / 60.0f);
    uint64_t alone[12];
    for (int t = 0; t < 12; t++) {
        purr_world_tick(&world);
        alone[t] = purr_world_hash(&world);
    }
    for (int t = 0; t < 12; t++) {
        purr_world_tick(&other);
        PURR_REQUIRE(purr_world_hash(&other) == alone[t]);
    }
    purr_world_free(&other);
    purr_world_free(&world);
}

#ifdef PURR_PURE_THREADS
typedef struct limited_jobs {
    const purr_jobs *pool;
    uint32_t threads;
    uint32_t runs;
    void (*work)(void *context, uint32_t thread);
    void *context;
} limited_jobs;

static void limited_work(void *context, const uint32_t thread)
{
    limited_jobs *limited = context;
    if (thread < limited->threads) limited->work(limited->context, thread);
}

static void limited_run(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    limited_jobs *limited = self;
    limited->runs++;
    limited->work = work;
    limited->context = context;
    limited->pool->run(limited->pool->self, limited_work, limited);
}

PURR_TEST(threads_give_what_one_thread_gives)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2) {
        printf("    one core: nothing to compare\n");
        return;
    }
    const uint32_t threads = pool->threads < 4 ? pool->threads : 4;
    limited_jobs limited = {.pool = pool, .threads = threads};
    const purr_jobs jobs = {.self = &limited, .threads = threads, .run = limited_run};
    purr_world many = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&many, 1.0f / 60.0f);
#ifdef PURR_HAS_CACHED
    purr_cached_free(); // The threads' ticks fill the tables: the one thread's then finds theirs
#endif
    for (int t = 0; t < 30; t++) {
        purr_world_tick_on(&many, &jobs);
        purr_world_tick(&world);
        if (purr_world_hash(&world) != purr_world_hash(&many)) printf("    %u threads differ at tick %d\n", threads, t);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&many));
    }
#ifndef __wasm__ // The web's ticks need more work before they take threads
    PURR_CHECK(limited.runs > 0);
#endif
#ifdef PURETEST_MERGED
    uint64_t hits, misses, dropped;
    counts(&hits, &misses, &dropped);
    PURR_CHECK(hits > 0 && misses > 0);
#endif
    purr_world_free(&many);
    purr_world_free(&world);
}
#endif
