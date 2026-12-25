// A per-entity system whose guard lets few rows through shares those rows out, not its entities (guarded_rows.purr):
// the rows with work go to every run and every task wherever they are in the order, and the world is one
// thread's, tick by tick, in its hash, its bytes and its deltas.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/time.h"
#include "purr_test.h"
#ifdef PURR_GUARDED_ROWS_THREADS
#include "purr/platform.h"
#endif

#define TICKS 16
#define GUARDED_ROWS_HASH UINT64_C(0x8c60494382950ea0)
#define LIVE_RUNS 16u // PURR_LIVE_RUNS, of the generated C: the runs a guard's few rows go in at most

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

// Whether every lane begun for a system's pieces was ended: none still says which page it took the place of
static bool ended(const purr_table *t, const purr_columns *c)
{
    for (uint32_t i = 0; i < t->chunks * c->count; i++) {
        if (t->pages[i] && t->pages[i]->was) return false;
    }
    return true;
}

static bool all_ended(const purr_world *w)
{
    return ended(&w->arch0_Chunk, &purr_columns_arch0_Chunk) && ended(&w->arch3_Chunk_Deep, &purr_columns_arch3_Chunk_Deep)
        && ended(&w->arch4_Chunk_Wet, &purr_columns_arch4_Chunk_Wet) && ended(&w->arch6_Chunk_Deep_Wet, &purr_columns_arch6_Chunk_Deep_Wet)
        && ended(&w->arch1_Unit, &purr_columns_arch1_Unit);
}

// The chunks spawned in a tick are the order's last, a twentieth of it: as shares of the entities they were the
// last two runs' (one or two tasks'). As shares of the rows the guard lets through they're in every run there is
// for them, three to a run, on one thread as on any
PURR_TEST(guarded_rows_few_are_in_every_run)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world); // Nothing to make yet: the first chunks came made
    PURR_CHECK(runs_used(&world, PURR_WHERE_Chunk) == 0);
    purr_world_tick(&world); // 48 chunks made, of 748
#ifdef PURR_GUARDED_ROWS_DEBUG // (A debugger's build shares out no guard's rows: its runs are shares of the entities)
    PURR_CHECK(runs_used(&world, PURR_WHERE_Chunk) > 0 && runs_used(&world, PURR_WHERE_Chunk) < LIVE_RUNS - 1u);
#else
    PURR_CHECK(runs_used(&world, PURR_WHERE_Chunk) == LIVE_RUNS - 1u);
#endif
    PURR_CHECK(purr_list_count(world.Log.made) > 0 && purr_list_count(world.Log.heard) > 0);
    // Nothing a run kept is left once its system is done
    for (uint32_t run = 0; run < PURR_HEAP_RUNS; run++) {
        const purr_heap *h = purr_heaps_of(&world.heap, PURR_WHERE_Chunk >> PURR_WHERE_HEAP_SHIFT | run << PURR_HEAP_ID_BITS);
        PURR_CHECK(!h->away && !h->held_count && !h->pending && !h->retired_count && !h->later_count);
    }
    purr_world_free(&world);
}

PURR_TEST(guarded_rows_on_threads_are_one_threads)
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
        PURR_CHECK(one.Crowd.woken == eight.Crowd.woken && one.Log.sparks == eight.Log.sparks);
        PURR_CHECK(memcmp(&one.Crowd.total, &eight.Crowd.total, sizeof one.Crowd.total) == 0);
        PURR_CHECK(all_ended(&eight)); // The chunks whose lanes were begun for the tasks are the ones ended after them
        // A system on one task went through its few marked rows' keys in the order every key's walk gives
        PURR_CHECK(one.Order.marked == one.Order.plain && eight.Order.marked == eight.Order.plain);
    }
    PURR_CHECK(one.Order.count > 700);
    PURR_CHECK(rounds >= (uint32_t)TICKS); // Every tick was worth threads
    // Everything happened: chunks made few at a time and half of them at once, units woken, spawned and gone
    PURR_CHECK(one.Tally.next > 700 + TICKS * 7 && purr_list_count(one.Log.made) > 700 && purr_list_count(one.Log.heard) == purr_list_count(one.Log.made));
    PURR_CHECK(purr_list_count(one.Log.woke) > 1300 && one.Log.sparks > 0 && one.Crowd.woken == one.Log.woken);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&kept);
    purr_world_free(&eight);
    purr_world_free(&one);
}

// A world's bytes, and a delta from a snapshot of it, give the same world back, and both go on as one; a snapshot
// rolled back and run again on one thread is the world the threads made
PURR_TEST(guarded_rows_pack_and_delta_give_the_world_back)
{
    static purr_world world, snapshot, back, later;
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 4; i++) purr_world_tick_on(&world, &fake);
    const uint64_t hash = purr_world_hash(&world);

    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == hash && same_bytes(&world, &back));

    purr_world_copy(&snapshot, &world);
    for (int i = 0; i < 3; i++) purr_world_tick_on(&world, &fake); // Ticks 4 to 6: half the chunks, half the units, few
    PURR_CHECK(purr_world_hash(&snapshot) == hash && same_bytes(&snapshot, &back));
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&world, &snapshot, NULL, 0, &delta_size);
    PURR_REQUIRE(delta != NULL);
    PURR_REQUIRE(purr_world_unpack_delta(&later, &back, delta, delta_size)); // From the unpacked copy of the same base
    free(delta);
    PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));

    static purr_world again;
    purr_world_copy(&again, &snapshot);
    for (int i = 0; i < 3; i++) purr_world_tick(&again);
    PURR_CHECK(purr_world_hash(&again) == purr_world_hash(&world) && same_bytes(&again, &world));
    purr_world_free(&again);

    for (int i = 0; i < 6; i++) {
        purr_world_tick_on(&world, &fake);
        purr_world_tick(&later);
        PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));
    }
    purr_world_free(&later);
    purr_world_free(&back);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}

// One game whichever build wrote it: the game's hash (its header's) and the world after a tick, its hash and its
// bytes, printed for purrc_guarded_rows_same, which runs this as it ships and as a debugger's build
// (purrc_e2e_guarded_rows_debug: rows whole, no guard's rows shared out, and the world's pointer to their keys
// there all the same) and holds the line against the other's. An editor's C# reads its player's library by the
// one hash, and a match is joined by it.
//
// After the first tick alone, where no chunk is made yet. From the second on the two builds' worlds are not one:
// Make's heaps' runs are shares of the few rows its guard lets through as shipped and of all its entities in a
// debugger's build, so a chunk's text is at another handle (16 ticks: 0x8c60494382950ea0 and 0x2831cea9e58f5003,
// 2026-12-05). Each build agrees with itself on any count of threads, which is what the tests here hold.
PURR_TEST(guarded_rows_game_is_every_builds)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    uint64_t sum = UINT64_C(0xCBF29CE484222325);
    for (uint32_t k = 0; k < size; k++) sum = (sum ^ bytes[k]) * UINT64_C(0x100000001B3);
    free(bytes);
    printf("guardedrows game %016llx, after a tick world %016llx, %u bytes %016llx\n", (unsigned long long)purr_game_api.hash,
           (unsigned long long)purr_world_hash(&world), size, (unsigned long long)sum);
    purr_world_free(&world);
}

// The world after 16 ticks, the same on every platform, configuration and count of threads
#ifdef PURR_GUARDED_ROWS_DEBUG
#undef GUARDED_ROWS_HASH
#define GUARDED_ROWS_HASH UINT64_C(0x2831cea9e58f5003) // A debugger's build's own (guarded_rows_game_is_every_builds)
#endif
PURR_TEST(guarded_rows_world_is_pinned)
{
    static purr_world world;
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < TICKS; i++) purr_world_tick_on(&world, &fake);
    if (purr_world_hash(&world) != GUARDED_ROWS_HASH) printf("    hash 0x%016llx\n", (unsigned long long)purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&world) == GUARDED_ROWS_HASH);
    purr_world_free(&world);
}

#ifdef PURR_GUARDED_ROWS_THREADS
static void alone(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 0);
}

// For measuring, from a release build with PURR_GUARDED_ROWS_TIME set: a tick's mean time on one thread and on the
// pool, over 200 ticks after 20 (three rounds, a snapshot taken every tick as a session takes one), and each
// system's from the jobs' profile.
PURR_TEST(guarded_rows_time)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!getenv("PURR_GUARDED_ROWS_TIME") || !pool) return;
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

PURR_TEST(guarded_rows_on_the_pool_are_one_threads)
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
        PURR_CHECK(purr_world_hash(&many) == GUARDED_ROWS_HASH);
        purr_world_free(&kept);
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif
