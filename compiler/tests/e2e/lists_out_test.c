#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

#define BIG 300000 // Bytes: 19 chunks

static purr_world world;
static purr_world snapshot;
static purr_world twin;
static purr_local local;
static purr_views views;

static uint8_t byte_at(const int i, const int seed)
{
    return (uint8_t)(i * 31 + (i >> 8) * 7 + seed * 13 + 1);
}

// A tick in which the game does what `op` says (see lists_out.purr's Run).
static void run(purr_world *w, const int op, const int count, const int seed, const int extra)
{
    w->Job.op = op;
    w->Job.count = count;
    w->Job.seed = seed;
    w->Job.extra = extra;
    purr_world_tick(w);
}

static void show(const int op, const int count, const int seed)
{
    local.Displayed.op = op;
    local.Displayed.count = count;
    local.Displayed.seed = seed;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

// Whether a list is the `count` bytes C makes from `seed`, but the one at `poked` (-1: none), which is another.
static bool bytes_are(const purr_heaps *heap, const purr_list l, const int count, const int seed, const int poked)
{
    if (purr_list_read_count(heap, l) != count) return false;
    for (int i = 0; i < count; i++) {
        const uint8_t *b = purr_list_read(heap, l, i, 1);
        if (!b || *b != (uint8_t)(byte_at(i, seed) ^ (i == poked ? 0xFF : 0))) return false;
    }
    return purr_list_read(heap, l, count, 1) == NULL;
}

static bool cells_are(const purr_heaps *heap, const purr_list l, const int count, const int seed)
{
    if (purr_list_read_count(heap, l) != count) return false;
    for (int i = 0; i < count; i++) {
        Cell expected;
        memset(&expected, 0, sizeof expected);
        expected.id = i + seed;
        expected.weight = (float)i * 0.5f;
        expected.alive = i % 3 == 0;
        const Cell *c = purr_list_read(heap, l, i, sizeof(Cell));
        if (!c || memcmp(c, &expected, sizeof expected) != 0) return false;
    }
    return true;
}

static bool chunked(const purr_heaps *heap, const purr_list l)
{
    return l.at && (purr_heap_block(purr_heaps_read(heap, l.at), purr_handle_offset(l.at))->b & PURR_LIST_CHUNKED);
}

static Blob blob_of(const purr_world *w, const int seed)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Blob(w, e) && purr_get_Blob(w, e).seed == seed) return purr_get_Blob(w, e);
    }
    return (Blob){0};
}

static bool blobs_are(const purr_world *w, const int count)
{
    bool right = true;
    for (int seed = 1; seed <= 3; seed++) {
        const Blob blob = blob_of(w, seed);
        right &= blob.seed == seed && bytes_are(&w->heap, blob.bytes, count * seed, seed, -1);
    }
    return right;
}

static uint32_t pages_apart(const purr_heaps *a, const purr_heaps *b)
{
    const uint32_t ours = purr_heaps_pages_apart(a, b), theirs = purr_heaps_pages_apart(b, a);
    uint32_t apart = ours > theirs ? ours : theirs;
    return apart;
}

PURR_TEST(lists_out_from_empty_to_a_few_to_chunks_and_back)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Store.image.at == 0);
    run(&world, 1, 100, 1, 0);
    PURR_CHECK(world.Store.said == 100 && bytes_are(&world.heap, world.Store.image, 100, 1, -1));
    PURR_CHECK(!chunked(&world.heap, world.Store.image) && purr_handle_world(world.Store.image.at) == PURR_IN_MATCH);
    run(&world, 1, BIG, 2, 0);
    PURR_CHECK(world.Store.said == BIG && bytes_are(&world.heap, world.Store.image, BIG, 2, -1));
    PURR_CHECK(chunked(&world.heap, world.Store.image));
    run(&world, 1, BIG + 50000, 3, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, BIG + 50000, 3, -1));
    run(&world, 1, 200000, 4, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, 200000, 4, -1));
    const uint64_t used = purr_heaps_used(&world.heap);
    run(&world, 1, 40, 5, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, 40, 5, -1));
    run(&world, 1, 0, 0, 0);
    PURR_CHECK(world.Store.said == 0 && purr_list_read_count(&world.heap, world.Store.image) == 0);
    run(&world, 1, BIG + 50000, 6, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, BIG + 50000, 6, -1) && purr_heaps_used(&world.heap) == used);
    run(&world, 7, 0, 0, 0);
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.image) == 0);
    run(&world, 1, 9, 7, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, 9, 7, -1) && !chunked(&world.heap, world.Store.image));

    run(&world, 1, BIG, 8, 0);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&twin, bytes, size));
    PURR_CHECK(purr_world_hash(&twin) == purr_world_hash(&world));
    run(&world, 1, 70000, 9, 0);
    run(&twin, 1, 70000, 9, 0);
    PURR_CHECK(purr_world_hash(&twin) == purr_world_hash(&world));
    PURR_CHECK(bytes_are(&twin.heap, twin.Store.image, 70000, 9, -1));
    free(bytes);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
    purr_world_free(&twin);
}

// Structs whose size is no power of two: a chunk holds 1364 of them, with room left over.
PURR_TEST(lists_out_structs_across_chunks)
{
    const int per = (int)(PURR_LIST_CHUNK / sizeof(Cell));
    purr_world_init(&world, 1.0f);
    run(&world, 2, 10, 1, 0);
    PURR_CHECK(world.Store.said == 10 && cells_are(&world.heap, world.Store.cells, 10, 1));
    run(&world, 2, per, 2, 0);
    PURR_CHECK(cells_are(&world.heap, world.Store.cells, per, 2) && !chunked(&world.heap, world.Store.cells));
    run(&world, 2, per + 1, 3, 0);
    PURR_CHECK(cells_are(&world.heap, world.Store.cells, per + 1, 3) && chunked(&world.heap, world.Store.cells));
    run(&world, 2, 30000, 4, 0);
    PURR_CHECK(cells_are(&world.heap, world.Store.cells, 30000, 4));
    run(&world, 2, per, 5, 0);
    PURR_CHECK(cells_are(&world.heap, world.Store.cells, per, 5));
    run(&world, 2, 2 * per + 1, 6, 0);
    PURR_CHECK(cells_are(&world.heap, world.Store.cells, 2 * per + 1, 6));
    run(&world, 2, 1, 7, 0);
    PURR_CHECK(cells_are(&world.heap, world.Store.cells, 1, 7));
    run(&world, 2, 0, 8, 0);
    PURR_CHECK(cells_are(&world.heap, world.Store.cells, 0, 8));
    purr_world_free(&world);
}

// The same bytes again write nothing and leave a snapshot sharing every heap page; a changed byte costs its chunk.
PURR_TEST(lists_out_writes_only_what_differs)
{
    purr_world_init(&world, 1.0f);
    run(&world, 1, BIG, 1, 0);
    purr_world_copy(&snapshot, &world);
    purr_world_copy(&twin, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    const uint64_t heap_before = purr_heaps_hash(0, &world.heap);

    run(&world, 1, BIG, 1, 0);
    run(&twin, 0, BIG, 1, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, BIG, 1, -1));
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&twin));
    PURR_CHECK(purr_heaps_hash(0, &world.heap) == heap_before);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 0);

    run(&world, 3, BIG, 1, 123456);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, BIG, 1, 123456));
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 1);
    PURR_CHECK(purr_heaps_hash(0, &world.heap) != heap_before);

    run(&world, 1, 1000, 9, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, 1000, 9, -1));
    run(&world, 7, 0, 0, 0);
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.image) == 0);
    PURR_CHECK(bytes_are(&snapshot.heap, snapshot.Store.image, BIG, 1, -1));
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    purr_world_free(&world);
    purr_world_free(&snapshot);
    purr_world_free(&twin);
}

PURR_TEST(lists_out_room_asked_twice_and_counts_said)
{
    purr_world_init(&world, 1.0f);
    run(&world, 4, 5000, 1, 20000);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, 5000, 1, -1));
    run(&world, 4, BIG, 2, 10);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, BIG, 2, -1));
    run(&world, 5, 1000, 3, 600);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, 600, 3, -1));
    run(&world, 5, 1000, 4, 5000);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, 1000, 4, -1));
    run(&world, 6, 800, 5, 0);
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.image) == 0);
    run(&world, 1, BIG, 6, 0);
    run(&world, 6, BIG, 7, 0);
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.image) == 0);
    purr_world_free(&world);
}

// A match's list through functions, structs and locals, read and made in one call or among a statement's reads.
PURR_TEST(lists_out_wherever_a_list_is)
{
    purr_world_init(&world, 1.0f);
    run(&world, 9, BIG, 5, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, BIG, 5, -1));
    run(&world, 10, 30000, 6, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.held.bytes, 30000, 6, -1) && world.Store.held.tag == 0);
    run(&world, 10, 12, 7, 0);
    PURR_CHECK(bytes_are(&world.heap, world.Store.held.bytes, 12, 7, -1));

    run(&world, 13, 5000, 0, 0);
    run(&world, 8, 0, 0, 0);
    PURR_CHECK(world.Job.result == 5000 && purr_list_read_count(&world.heap, world.Store.doubles) == 5000);
    bool doubled = true;
    for (int i = 0; i < 5000; i++) {
        const float *twice = purr_list_read(&world.heap, world.Store.doubles, i, sizeof(float));
        doubled &= twice && *twice == (float)i;
    }
    PURR_CHECK(doubled);
    run(&world, 13, 3, 0, 0);
    run(&world, 8, 0, 0, 0);
    PURR_CHECK(world.Job.result == 3 && purr_list_read_count(&world.heap, world.Store.doubles) == 3);
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.halves) == 3);

    run(&world, 11, 50, 3, 0);
    PURR_CHECK(world.Job.result == 8);
    run(&world, 11, 700000, 4, 0);
    PURR_CHECK(world.Job.result == 8);
    PURR_CHECK(purr_scratch_mark() == 0);
    run(&world, 1, 500, 1, 0);
    run(&world, 14, 20000, 2, 0);
    PURR_CHECK(world.Job.result == 1 && bytes_are(&world.heap, world.Store.image, 500, 1, -1));

    run(&world, 12, 0, 0, 0);
    PURR_CHECK(world.Job.result == 3544);
    PURR_CHECK(bytes_are(&world.heap, world.Store.image, 4, 1, -1));
    purr_world_free(&world);
}

// A component's list, which a system makes for each entity it runs for.
PURR_TEST(lists_out_for_each_entity)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(blobs_are(&world, 0));
    run(&world, 15, 10, 0, 0);
    PURR_CHECK(blobs_are(&world, 10));
    purr_world_copy(&snapshot, &world);
    run(&world, 15, 9000, 0, 0);
    PURR_CHECK(blobs_are(&world, 9000) && !chunked(&world.heap, blob_of(&world, 1).bytes));
    PURR_CHECK(chunked(&world.heap, blob_of(&world, 2).bytes) && chunked(&world.heap, blob_of(&world, 3).bytes));
    run(&world, 15, 7000, 0, 0);
    PURR_CHECK(blobs_are(&world, 7000));
    run(&world, 15, 0, 0, 0);
    PURR_CHECK(blobs_are(&world, 0));
    run(&world, 15, 3, 0, 0);
    PURR_CHECK(blobs_are(&world, 3));
    PURR_CHECK(blobs_are(&snapshot, 10));
    purr_world_free(&world);
    purr_world_free(&snapshot);
}

PURR_TEST(lists_out_in_the_local_world)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    const uint64_t before = purr_world_hash(&world);
    show(1, 100, 1);
    PURR_CHECK(local.Displayed.said == 100 && bytes_are(&local.heap, local.Displayed.image, 100, 1, -1));
    PURR_CHECK(purr_handle_where(local.Displayed.image.at) == PURR_IN_LOCAL);
    show(1, BIG, 2);
    PURR_CHECK(bytes_are(&local.heap, local.Displayed.image, BIG, 2, -1) && chunked(&local.heap, local.Displayed.image));
    show(1, 30, 3);
    PURR_CHECK(bytes_are(&local.heap, local.Displayed.image, 30, 3, -1));
    show(7, 0, 0);
    PURR_CHECK(purr_list_read_count(&local.heap, local.Displayed.image) == 0);
    show(1, BIG, 4);
    PURR_CHECK(bytes_are(&local.heap, local.Displayed.image, BIG, 4, -1));
    PURR_CHECK(purr_world_hash(&world) == before);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_local_free(&local);
    purr_world_free(&world);
}
