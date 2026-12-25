// Each owner's text, lists and grids are in a heap of its own (heaps.purr):
// systems that change different owners' run at the same time, and the world is
// one thread's, heap by heap, tick by tick, and through its bytes and a delta.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_HEAPS_THREADS
#include "purr/platform.h"
#endif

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

static bool same_ints(const purr_world *a, const purr_list la, const purr_world *b, const purr_list lb)
{
    if (purr_list_read_count(&a->heap, la) != purr_list_read_count(&b->heap, lb)) return false;
    for (int32_t i = 0; i < purr_list_read_count(&a->heap, la); i++) {
        const int32_t *x = purr_list_read(&a->heap, la, i, sizeof(int32_t));
        const int32_t *y = purr_list_read(&b->heap, lb, i, sizeof(int32_t));
        if (!x || !y || *x != *y) return false;
    }
    return true;
}

static bool same_text(const purr_world *a, const purr_text ta, const purr_world *b, const purr_text tb)
{
    const purr_str x = purr_text_read(&a->heap, ta), y = purr_text_read(&b->heap, tb);
    return x.bytes == y.bytes && memcmp(x.ptr, y.ptr, (size_t)x.bytes) == 0;
}

static bool same_names(const purr_world *a, const purr_world *b)
{
    const int32_t count = purr_list_read_count(&a->heap, a->Roster.names);
    if (count != purr_list_read_count(&b->heap, b->Roster.names)) return false;
    for (int32_t i = 0; i < count; i++) {
        const purr_text *x = purr_list_read(&a->heap, a->Roster.names, i, sizeof(purr_text));
        const purr_text *y = purr_list_read(&b->heap, b->Roster.names, i, sizeof(purr_text));
        if (!x || !y || !same_text(a, *x, b, *y)) return false;
    }
    return true;
}

// What code would read of the two worlds is the same, whatever their heaps' bytes are
static bool same_values(const purr_world *a, const purr_world *b)
{
    return same_ints(a, a->Ledger.entries, b, b->Ledger.entries) && same_text(a, a->Ledger.last, b, b->Ledger.last)
        && same_names(a, b) && a->Tally.ticks == b->Tally.ticks && a->Tally.ghosts == b->Tally.ghosts;
}

// The owners have heaps of their own: their handles say which, and no two the same
PURR_TEST(heaps_owners_have_heaps_of_their_own)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const uint32_t ledger = purr_handle_where(world.Ledger.entries.at), last = purr_handle_where(world.Ledger.last.at);
    const uint32_t roster = purr_handle_where(world.Roster.names.at);
    PURR_CHECK(ledger == PURR_WHERE_Ledger && last == ledger && roster == PURR_WHERE_Roster);
    PURR_CHECK(PURR_WHERE_Ledger != PURR_IN_MATCH && PURR_WHERE_Roster != PURR_IN_MATCH && PURR_WHERE_Ledger != PURR_WHERE_Roster);
    PURR_CHECK(PURR_WHERE_Board != PURR_WHERE_Ledger && PURR_WHERE_Pack != PURR_WHERE_Trail && PURR_WHERE_Ghost != PURR_WHERE_Named);
    // ...and what a list's elements hold is in their list's heap
    const purr_text *name = purr_list_read(&world.heap, world.Roster.names, 0, sizeof *name);
    PURR_REQUIRE(name != NULL);
    PURR_CHECK(purr_handle_where(name->at) == PURR_WHERE_Roster);
    // Nothing of the match's own: every block is an owner's
    PURR_CHECK(purr_heaps_of(&world.heap, 0u)->most == 0);
    PURR_CHECK(purr_heaps_used(&world.heap) > 0 && !purr_heaps_pending(&world.heap));
    purr_world_free(&world);
}

PURR_TEST(heaps_on_threads_are_one_threads)
{
    static purr_world one, eight;
    purr_world_init(&one, 1.0f);
    purr_world_init(&eight, 1.0f);
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    for (int i = 0; i < 12; i++) {
        purr_world_tick(&one);
        purr_world_tick_on(&eight, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&eight));
        PURR_CHECK(same_values(&one, &eight));
    }
    PURR_CHECK(rounds >= 12u); // Every tick was worth threads
    PURR_CHECK(one.Tally.ghosts > 100 && purr_list_read_count(&one.heap, one.Roster.names) > 100);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&eight);
    purr_world_free(&one);
}

// A world's bytes, and a delta from a snapshot of it, give the same world back: every heap, by its owner
PURR_TEST(heaps_pack_and_delta_give_the_world_back)
{
    static purr_world world, snapshot, back, later;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    const uint64_t hash = purr_world_hash(&world);

    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == hash && same_values(&world, &back));

    // A snapshot shares the world's pages; three ticks on, the delta carries what changed
    purr_world_copy(&snapshot, &world);
    PURR_CHECK(purr_heaps_pages_apart(&world.heap, &snapshot.heap) == 0);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&snapshot) == hash && purr_heaps_pages_apart(&world.heap, &snapshot.heap) > 0);
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&world, &snapshot, NULL, 0, &delta_size);
    PURR_REQUIRE(delta != NULL);
    PURR_REQUIRE(purr_world_unpack_delta(&later, &back, delta, delta_size)); // From the unpacked copy of the same base
    free(delta);
    PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_values(&world, &later));

    // ...and both go on as one
    for (int i = 0; i < 4; i++) {
        purr_world_tick(&world);
        purr_world_tick(&later);
        PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world));
    }
    purr_world_free(&later);
    purr_world_free(&back);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}

#ifdef PURR_HEAPS_THREADS
PURR_TEST(heaps_on_the_pool_are_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world one, many;
    for (int attempt = 0; attempt < 5; attempt++) {
        purr_world_init(&one, 1.0f);
        purr_world_init(&many, 1.0f);
        for (int i = 0; i < 12; i++) {
            purr_world_tick(&one);
            purr_world_tick_on(&many, pool);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
            PURR_CHECK(same_values(&one, &many));
        }
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif
