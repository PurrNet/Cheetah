// A per-entity system that changes its rows' grids goes in runs on threads
// (row_grids.purr), each run's blocks in a heap of its own and a grid moved
// whole into the heap of the run that adds a chunk to it: the world is one
// thread's, tick by tick, in its hash, its bytes and its deltas.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/time.h"
#include "purr_test.h"
#ifdef PURR_ROW_GRIDS_THREADS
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

static purr_heap *run_heap(purr_world *w, const uint32_t where, const uint32_t run)
{
    return purr_heaps_of(&w->heap, where >> PURR_WHERE_HEAP_SHIFT | run << PURR_HEAP_ID_BITS);
}

// How many of an owner's runs' heaps have handed anything out, past the first.
static uint32_t runs_used(purr_world *w, const uint32_t where)
{
    uint32_t used = 0;
    for (uint32_t run = 1; run < PURR_HEAP_RUNS; run++) used += run_heap(w, where, run)->most != 0;
    return used;
}

// Each chunk's grids, by the runs' heaps they're in: how many grids are in a heap past the first, and every
// cell's sum, read from outside as a host would
typedef struct grid_census {
    uint32_t chunks, grids, in_runs;
    uint64_t cells;
} grid_census;

static void count_grid(grid_census *c, const purr_world *w, const purr_grid g, const purr_grid_shape *s)
{
    if (!g.at) return;
    c->grids++;
    c->in_runs += purr_handle_where(g.at) >> PURR_WHERE_RUN_SHIFT != 0;
    const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(purr_heap_block(purr_heaps_read(&w->heap, g.at), purr_handle_offset(g.at)) + 1);
    for (uint32_t r = 0; r < d->records; r++) {
        const purr_grid_record *record = &purr_grid_records(d)[r];
        const int32_t side[3] = {1 << s->shift[0], 1 << s->shift[1], s->dims == 3 ? 1 << s->shift[2] : 1};
        for (int32_t z = 0; z < side[2]; z += 5) {
            for (int32_t y = 0; y < side[1]; y += 3) {
                for (int32_t x = 0; x < side[0]; x += 7) {
                    const uint8_t *cell = purr_grid_read(&w->heap, g, record->chunk[0] * side[0] + x, record->chunk[1] * side[1] + y,
                                                         record->chunk[2] * side[2] + z, s);
                    c->cells += cell ? *cell : 0u;
                }
            }
        }
    }
}

static void count_chunk(grid_census *c, const purr_world *w, const Chunk chunk)
{
    c->chunks++;
    count_grid(c, w, chunk.blocks, &purr_shape_Grid3_Block);
    count_grid(c, w, chunk.marks, &purr_shape_Grid2_byte);
    count_grid(c, w, chunk.kept, &purr_shape_Grid2_byte);
}

#define COUNT_ROWS(c, w, arch)                                                                                                   \
    for (uint32_t row = 0; row < (w)->arch.count; row++) {                                                                       \
        if (!PURR_ROW_GONE(w, arch, row)) count_chunk(c, w, PURR_AT(w, arch, Chunk, row));                                     \
    }

static grid_census census(const purr_world *w)
{
    grid_census c = {0};
    COUNT_ROWS(&c, w, arch0_Chunk);
    COUNT_ROWS(&c, w, arch1_Chunk_Deep);
    COUNT_ROWS(&c, w, arch2_Chunk_Idle);
    COUNT_ROWS(&c, w, arch3_Chunk_Deep_Idle);
    return c;
}

PURR_TEST(row_grids_runs_have_heaps_of_their_own)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    // On one thread too: the runs are the entities' order's, not the threads'
    PURR_CHECK(runs_used(&world, PURR_WHERE_Chunk) == PURR_HEAP_RUNS - 1u);
    const grid_census c = census(&world);
    PURR_CHECK(c.chunks >= 300 && c.grids > 2 * c.chunks && c.in_runs > c.grids / 2 && c.cells > 0);
    PURR_CHECK(!purr_heaps_pending(&world.heap) && world.Tally.sum > 0 && world.Tally.ticks == 4);
    // Nothing a run kept is left once its system is done
    for (uint32_t run = 0; run < PURR_HEAP_RUNS; run++) {
        const purr_heap *h = run_heap(&world, PURR_WHERE_Chunk, run);
        PURR_CHECK(!h->away && !h->held_count && !h->pending && !h->retired_count && !h->later_count);
    }
    purr_world_free(&world);
}

PURR_TEST(row_grids_on_threads_are_one_threads)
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
        const grid_census a = census(&one), b = census(&eight);
        PURR_CHECK(a.chunks == b.chunks && a.grids == b.grids && a.in_runs == b.in_runs && a.cells == b.cells);
        PURR_CHECK(one.Tally.sum == eight.Tally.sum && one.Tally.next == eight.Tally.next);
    }
    PURR_CHECK(rounds >= (uint32_t)TICKS); // Every tick was worth threads
    PURR_CHECK(one.Tally.next > 300 + 50);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&kept);
    purr_world_free(&eight);
    purr_world_free(&one);
}

// A world's bytes, and a delta from a snapshot of it, give the same world back, every run's heap with it, and
// both go on as one; a snapshot taken between ticks is the world it was when the world has gone on
PURR_TEST(row_grids_pack_and_delta_give_the_world_back)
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

#ifdef PURR_ROW_GRIDS_THREADS
static void alone(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 0);
}

// For measuring, from a release build with PURR_ROW_GRIDS_TIME set: a tick's
// mean time on one thread and on the pool, over 200 ticks after 20 (three
// rounds, a snapshot taken every tick as a session takes one, and the world
// hashed on this thread), and each system's from the jobs' profile.
PURR_TEST(row_grids_time)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!getenv("PURR_ROW_GRIDS_TIME") || !pool) return;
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
            printf("    %s: %.3f ms a tick (%u chunks), systems %.3f:", threads ? "the pool" : "one thread",
                   (double)(purr_time_now_ns() - began) / 200.0 / 1e6, census(&world).chunks, profile.systems_ms / profile.ticks);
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

PURR_TEST(row_grids_on_the_pool_are_one_threads)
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
