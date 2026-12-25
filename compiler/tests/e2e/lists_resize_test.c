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

// A tick in which the game does what `op` says (see lists_resize.purr's Run).
static void run(purr_world *w, const int op, const int count)
{
    w->Job.op = op;
    w->Job.count = count;
    purr_world_tick(w);
}

static void show(const int count)
{
    local.Displayed.count = count;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

// Whether the world's bytes are what Run's filling left up to `filled`, and zeros from there up to `count`.
static bool bytes_are(const purr_world *w, const int filled, const int count)
{
    if (purr_list_read_count(&w->heap, w->Store.bytes) != count) return false;
    for (int i = 0; i < count; i++) {
        const uint8_t *b = purr_list_read(&w->heap, w->Store.bytes, i, 1);
        if (!b || *b != (i < filled ? (uint8_t)(i * 7 + 3) : 0)) return false;
    }
    return true;
}

static uint32_t chunks(const purr_world *w, const purr_list l)
{
    const purr_block *b = purr_heap_block(purr_heaps_read(&w->heap, l.at), purr_handle_offset(l.at));
    return l.at && (b->b & PURR_LIST_CHUNKED) ? b->b & ~PURR_LIST_CHUNKED : 0u;
}

static uint32_t pages_apart(const purr_heaps *a, const purr_heaps *b)
{
    const uint32_t ours = purr_heaps_pages_apart(a, b), theirs = purr_heaps_pages_apart(b, a);
    uint32_t apart = ours > theirs ? ours : theirs;
    return apart;
}

PURR_TEST(lists_resize_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    const Results r = world.Results;
    if (r.firstFailure) printf("    check %d failed\n", (int)r.firstFailure);
    PURR_CHECK(r.checks == 37);
    PURR_CHECK(r.passed == r.checks);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
}

// A snapshot keeps what the list had and shares the chunks a resize leaves alone.
PURR_TEST(lists_resize_snapshots_and_chunks)
{
    purr_world_init(&world, 1.0f);
    run(&world, 0, 0);
    run(&world, 1, 0);
    run(&world, 1, BIG);
    PURR_CHECK(bytes_are(&world, 0, BIG) && chunks(&world, world.Store.bytes) == 19);
    run(&world, 2, 0);
    PURR_CHECK(bytes_are(&world, BIG, BIG));
    purr_world_copy(&snapshot, &world);
    purr_world_copy(&twin, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    const uint64_t used = purr_heaps_used(&world.heap);

    run(&world, 1, BIG);
    run(&twin, 0, BIG);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 0);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&twin));

    run(&world, 1, BIG - 1000);
    PURR_CHECK(bytes_are(&world, BIG - 1000, BIG - 1000) && pages_apart(&world.heap, &snapshot.heap) == 2);
    run(&world, 1, BIG);
    PURR_CHECK(bytes_are(&world, BIG - 1000, BIG) && pages_apart(&world.heap, &snapshot.heap) == 2);

    run(&world, 1, 100000);
    PURR_CHECK(bytes_are(&world, 100000, 100000) && chunks(&world, world.Store.bytes) == 7);
    run(&world, 1, BIG);
    PURR_CHECK(bytes_are(&world, 100000, BIG) && purr_heaps_used(&world.heap) == used);
    run(&world, 1, 5);
    PURR_CHECK(bytes_are(&world, 5, 5));
    run(&world, 1, 0);
    PURR_CHECK(bytes_are(&world, 0, 0));
    run(&world, 1, BIG);
    PURR_CHECK(bytes_are(&world, 0, BIG) && purr_heaps_used(&world.heap) == used);

    PURR_CHECK(bytes_are(&snapshot, BIG, BIG));
    PURR_CHECK(purr_world_hash(&snapshot) == before);

    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    purr_world_free(&twin);
    PURR_REQUIRE(purr_world_unpack(&twin, bytes, size));
    PURR_CHECK(purr_world_hash(&twin) == purr_world_hash(&world));
    run(&world, 1, 123456);
    run(&twin, 1, 123456);
    PURR_CHECK(purr_world_hash(&twin) == purr_world_hash(&world) && bytes_are(&twin, 0, 123456));
    free(bytes);
    purr_world_free(&world);
    purr_world_free(&snapshot);
    purr_world_free(&twin);
}

// Text that elements held goes back to the heap with them.
PURR_TEST(lists_resize_lets_go_of_text)
{
    purr_world_init(&world, 1.0f);
    run(&world, 0, 0);
    run(&world, 3, 0);
    run(&world, 4, 6000);
    // 8-byte texts, 2,046 to a chunk
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.names) == 6000 && chunks(&world, world.Store.names) == 3);
    run(&world, 3, 10);
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.names) == 10 && chunks(&world, world.Store.names) == 1);
    const purr_text *ninth = purr_list_read(&world.heap, world.Store.names, 9, sizeof(purr_text));
    PURR_REQUIRE(ninth != NULL);
    const purr_str name = purr_text_read(&world.heap, *ninth);
    PURR_CHECK(name.bytes == 6 && memcmp(name.ptr, "name 9", 6) == 0);
    run(&world, 3, 0);
    run(&world, 4, 6000);
    const uint64_t used = purr_heaps_used(&world.heap);
    run(&world, 3, 10);
    run(&world, 3, 0);
    run(&world, 4, 6000);
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.names) == 6000 && purr_heaps_used(&world.heap) == used);
    purr_world_free(&world);
}

PURR_TEST(lists_resize_in_the_local_world)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    const uint64_t before = purr_world_hash(&world);
    show(10);
    PURR_CHECK(purr_list_read_count(&local.heap, local.Displayed.numbers) == 10 && local.Displayed.sum == 1);
    PURR_CHECK(purr_handle_where(local.Displayed.numbers.at) == PURR_IN_LOCAL);
    show(50000);
    PURR_CHECK(purr_list_read_count(&local.heap, local.Displayed.numbers) == 50000 && local.Displayed.sum == 2);
    show(20);
    PURR_CHECK(purr_list_read_count(&local.heap, local.Displayed.numbers) == 20 && local.Displayed.sum == 2);
    show(0);
    PURR_CHECK(purr_list_read_count(&local.heap, local.Displayed.numbers) == 0 && local.Displayed.sum == 0);
    show(50000);
    PURR_CHECK(local.Displayed.sum == 1);
    PURR_CHECK(purr_world_hash(&world) == before);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_local_free(&local);
    purr_world_free(&world);
}
