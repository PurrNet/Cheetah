// A per-entity system that changes its rows' text and lists goes in runs on
// threads (row_heaps.purr), each run's blocks in a heap of its own: the world
// is one thread's, tick by tick, in its hash, its bytes and its deltas.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/time.h"
#include "purr_test.h"
#ifdef PURR_ROW_HEAPS_THREADS
#include "purr/platform.h"
#endif

#define TICKS 14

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

// The world as bytes: its length, in memory the caller frees.
static uint8_t *packed(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size);
    if (bytes && purr_world_pack(w, bytes, *size) != *size) *size = 0;
    return bytes;
}

static bool same_bytes(const purr_world *a, const purr_world *b)
{
    uint32_t na, nb;
    uint8_t *x = packed(a, &na), *y = packed(b, &nb);
    const bool same = x && y && na && na == nb && memcmp(x, y, na) == 0;
    free(x);
    free(y);
    return same;
}

// How many of an owner's runs' heaps have handed anything out, past the first.
static uint32_t runs_used(purr_world *w, const uint32_t where)
{
    uint32_t used = 0;
    for (uint32_t run = 1; run < PURR_HEAP_RUNS; run++) {
        used += purr_heaps_of(&w->heap, where >> PURR_WHERE_HEAP_SHIFT | run << PURR_HEAP_ID_BITS)->most != 0;
    }
    return used;
}

PURR_TEST(row_heaps_runs_have_heaps_of_their_own)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    // On one thread too: the runs are the entities' order's, not the threads'
    PURR_CHECK(runs_used(&world, PURR_WHERE_Bag) == PURR_HEAP_RUNS - 1u);
    PURR_CHECK(runs_used(&world, PURR_WHERE_Told) > 0 && runs_used(&world, PURR_WHERE_Echo) > 0);
    PURR_CHECK(runs_used(&world, PURR_WHERE_Crate) == PURR_HEAP_RUNS - 1u); // Though it's only written whole
    PURR_CHECK(!purr_heaps_pending(&world.heap) && world.Tally.sum > 0 && world.Tally.told > 0 && world.Tally.echoes > 0);
    // Nothing a run kept is left once its system is done
    for (uint32_t run = 0; run < PURR_HEAP_RUNS; run++) {
        const purr_heap *h = purr_heaps_of(&world.heap, PURR_WHERE_Bag >> PURR_WHERE_HEAP_SHIFT | run << PURR_HEAP_ID_BITS);
        PURR_CHECK(!h->away && !h->held_count && !h->pending && !h->retired_count && !h->later_count);
    }
    purr_world_free(&world);
}

PURR_TEST(row_heaps_on_threads_are_one_threads)
{
    static purr_world one, eight, kept;
    purr_world_init(&one, 1.0f);
    purr_world_init(&eight, 1.0f);
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&kept, &eight); // Its pages are shared every tick, as a session's are
        purr_world_tick(&one);
        purr_world_tick_on(&eight, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&eight));
        PURR_CHECK(same_bytes(&one, &eight));
        PURR_CHECK(one.Tally.sum == eight.Tally.sum && one.Tally.told == eight.Tally.told && one.Tally.echoes == eight.Tally.echoes);
    }
    PURR_CHECK(rounds >= (uint32_t)TICKS); // Every tick was worth threads
    PURR_CHECK(one.Tally.next > 900 + 100 && one.Tally.told > 1000);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&kept);
    purr_world_free(&eight);
    purr_world_free(&one);
}

// A world's bytes, and a delta from a snapshot of it, give the same world back, every run's heap with it, and
// both go on as one; a snapshot taken between ticks is the world it was when the world has gone on
PURR_TEST(row_heaps_pack_and_delta_give_the_world_back)
{
    static purr_world world, snapshot, back, later;
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 6; i++) purr_world_tick_on(&world, &fake);
    const uint64_t hash = purr_world_hash(&world);

    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == hash && same_bytes(&world, &back));

    purr_world_copy(&snapshot, &world);
    PURR_CHECK(purr_heaps_pages_apart(&world.heap, &snapshot.heap) == 0);
    for (int i = 0; i < 3; i++) purr_world_tick_on(&world, &fake);
    PURR_CHECK(purr_world_hash(&snapshot) == hash && same_bytes(&snapshot, &back));
    PURR_CHECK(purr_heaps_pages_apart(&world.heap, &snapshot.heap) > 0);
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&world, &snapshot, NULL, 0, &delta_size);
    PURR_REQUIRE(delta != NULL);
    PURR_REQUIRE(purr_world_unpack_delta(&later, &back, delta, delta_size)); // From the unpacked copy of the same base
    free(delta);
    PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));

    // Rolled back to the snapshot and run again, on one thread: the same three ticks
    static purr_world again;
    purr_world_copy(&again, &snapshot);
    for (int i = 0; i < 3; i++) purr_world_tick(&again);
    PURR_CHECK(purr_world_hash(&again) == purr_world_hash(&world) && same_bytes(&again, &world));
    purr_world_free(&again);

    for (int i = 0; i < 4; i++) {
        purr_world_tick_on(&world, &fake);
        purr_world_tick(&later);
        PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));
    }
    purr_world_free(&later);
    purr_world_free(&back);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}

#ifdef PURR_ROW_HEAPS_THREADS
static void alone(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 0);
}

// For measuring, from a release build with PURR_ROW_HEAPS_TIME set: a tick's
// mean time on one thread and on the pool, over 200 ticks after 20 (three
// rounds, a snapshot taken every tick as a session takes one), and each
// system's from the jobs' profile.
PURR_TEST(row_heaps_time)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!getenv("PURR_ROW_HEAPS_TIME") || !pool) return;
    static purr_world world, kept;
    static purr_profile profile;
    for (int round = 0; round < 3; round++) {
        for (int threads = 0; threads < 2; threads++) {
            purr_jobs jobs = threads ? *pool : (purr_jobs){.threads = 1u, .run = alone};
            jobs.profile = &profile;
            purr_world_init(&world, 1.0f);
            uint64_t began = 0;
            for (int i = 0; i < 220; i++) {
                if (i == 20) {
                    began = purr_time_now_ns();
                    purr_profile_clear(&profile);
                }
                purr_world_copy(&kept, &world);
                purr_world_tick_on(&world, &jobs);
                (void)purr_world_hash(&world);
            }
            printf("    %s: %.3f ms a tick, systems %.3f:", threads ? "the pool" : "one thread",
                   (double)(purr_time_now_ns() - began) / 200.0 / 1e6, profile.systems_ms / profile.ticks);
            for (uint32_t k = 0; k < profile.systems.count; k++) {
                printf(" %s %.3f", profile.systems.items[k].name, profile.systems.items[k].total / profile.ticks);
            }
            printf("\n");
            purr_world_free(&kept);
            purr_world_free(&world);
            purr_profile_free(&profile);
        }
    }
}

PURR_TEST(row_heaps_on_the_pool_are_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world one, many, kept;
    for (int attempt = 0; attempt < 5; attempt++) {
        purr_world_init(&one, 1.0f);
        purr_world_init(&many, 1.0f);
        for (int i = 0; i < TICKS; i++) {
            purr_world_copy(&kept, &many); // Its pages are shared every tick, as a session's are
            purr_world_tick(&one);
            purr_world_tick_on(&many, pool);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
            PURR_CHECK(same_bytes(&one, &many));
        }
        purr_world_free(&kept);
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif
