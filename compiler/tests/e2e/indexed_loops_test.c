#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

#ifdef PURR_IX_THREADS
#include "purr/platform.h"
#endif

// indexed_loops.purr, built with its loops' indexes (IXTEST_INDEXED) and without: each build prints what its
// world and its views came to, tick by tick, as `ixloops` lines, which purrc_indexed_loops_same compares. Each
// also checks itself: a snapshot taken, run on and rolled back to gives the same ticks again, threads give what
// one thread does, and the loops found something.

static purr_world world;
static purr_world snapshot;
static purr_local local;
static purr_views views;

static purr_event_log events; // What local handlers hear of each tick

static uint64_t frame(void)
{
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    return (uint64_t)local.Drawn.rows * 1000003u + (uint64_t)local.Drawn.helper;
}

PURR_TEST(indexed_loops_give_what_plain_loops_give)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    uint64_t at[80] = {0};
    int swings = 0, swung_most = 0; // Ticks Swing's loop found rows in, and found most of them in
    int ranged = 0, kinds = 0, marks = 0, helped = 0, doubled = 0; // Ticks exact keys found cells in, and found two at a place
    for (int t = 0; t < 80; t++) {
        purr_world_tick_events(&world, NULL, &events);
        const uint64_t drawn = frame();
        at[t] = purr_world_hash(&world);
        printf("ixloops %d %016" PRIx64 " %" PRIu64 " %.9g %d %d %d %d %.9g %d %d %d %d %d %d %.9g", t, at[t], drawn, (double)local.Drawn.sum,
               world.Stats.teams, world.Stats.low, world.Stats.band, world.Stats.tagged, (double)world.Stats.sum,
               world.Stats.around, world.Stats.shifting, world.Sparks.warm, local.Drawn.glanced, local.Drawn.marked,
               world.Stats.swing, (double)world.Stats.swung);
        printf(" %d %d %d %d %d %d %d %d %d %d %016" PRIx64 " %d\n", world.Found.places, world.Found.keys, world.Found.ranged,
               world.Found.kinds, world.Found.marks, world.Found.listed, world.Found.helped, world.Found.pinged,
               world.Found.floats, world.Found.converted, (uint64_t)world.Found.sum, local.Drawn.cells);
        // Keys compared as doubles and floats find their neighbours too: more than the exact keys do
        PURR_CHECK(world.Found.converted > world.Found.keys);
        // A place and a dimension, or the long they pack to: the same cells
        PURR_CHECK(world.Found.places == world.Found.keys);
        swings += world.Stats.swing > 0;
        swung_most += world.Stats.swing > 2000;
        ranged += world.Found.ranged > 0;
        kinds += world.Found.kinds > 0;
        marks += world.Found.marks > 0;
        helped += world.Found.helped > 0;
        doubled += world.Found.places > 24;
        if (t == 30) purr_world_copy(&snapshot, &world);
    }
    PURR_CHECK(world.Stats.teams > 0 && world.Stats.low > 0 && world.Stats.band > 0 && world.Stats.tagged > 0);
    PURR_CHECK(local.Drawn.rows > 0 && local.Drawn.helper > 0);
    PURR_CHECK(world.Stats.around > 0 && world.Stats.shifting > 0 && local.Drawn.marked > 0);
    PURR_CHECK(local.Drawn.glanced > 0);
    PURR_CHECK(swings > swung_most && swung_most > 0); // Few rows on some ticks, most on others
    PURR_CHECK(ranged > 40 && kinds > 40 && marks > 40 && helped > 40 && doubled > 0);
    PURR_CHECK(world.Found.listed > 0 && world.Found.pinged > 0 && world.Found.floats > 0 && local.Drawn.cells > 0);
#ifdef IXTEST_INDEXED
    PURR_CHECK(world.purr_index_cache != NULL);
    PURR_CHECK(local.purr_index_cache != NULL);
#endif
    // Back to tick 30, and on again: the cache holds pages of ticks since, which the restored world doesn't have
    purr_world_copy(&world, &snapshot);
    for (int t = 31; t < 80; t++) {
        purr_world_tick(&world);
        if (purr_world_hash(&world) != at[t]) printf("    differs after rolling back, at tick %d\n", t);
        PURR_REQUIRE(purr_world_hash(&world) == at[t]);
    }
    // A copy starts with no cache of its own, and packed bytes carry none
    purr_world copy = {0};
    purr_world_copy(&copy, &world);
    purr_world_tick(&copy);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, size) == size);
    purr_world unpacked = {0};
    PURR_REQUIRE(purr_world_unpack(&unpacked, bytes, size));
    purr_world_tick(&unpacked);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&unpacked) == purr_world_hash(&world));
    free(bytes);
    purr_world_free(&unpacked);
    purr_world_free(&copy);
    purr_world_free(&snapshot);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}

#ifdef PURR_IX_THREADS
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

PURR_TEST(indexed_loops_on_threads_give_what_one_thread_gives)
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
    for (int t = 0; t < 40; t++) {
        purr_world_tick(&world);
        purr_world_tick_on(&many, &jobs);
        if (purr_world_hash(&world) != purr_world_hash(&many)) printf("    %u threads differ at tick %d\n", threads, t);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&many));
    }
#ifndef __wasm__ // The web's ticks need more work before they take threads
    PURR_CHECK(limited.runs > 0);
#endif
    purr_world_free(&many);
    purr_world_free(&world);
}
#endif
