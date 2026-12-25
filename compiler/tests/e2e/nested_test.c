#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world copy;
static purr_local local;

// Whether two worlds hold the same: the same bytes (purr_world_pack, which
// leaves out where their pages are), and the same hash.
static bool same(const purr_world *a, const purr_world *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size);
    uint8_t *y = malloc(size);
    purr_world_pack(a, x, size);
    purr_world_pack(b, y, size);
    const bool equal = memcmp(x, y, size) == 0;
    free(x);
    free(y);
    return equal && purr_world_hash(a) == purr_world_hash(b);
}

static purr_entity grid_entity;

PURR_TEST(nested_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    grid_entity = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    purr_world_tick(&world); // The event's handler runs at the end of the tick it's sent in: the first; a second tick settles it
    PURR_REQUIRE(purr_has_Results(&world, grid_entity));
    const Results r = purr_get_Results(&world, grid_entity);
    if (r.firstFailure) printf("    check %d failed\n", (int)r.firstFailure);
    const purr_str shown = purr_text_read(&world.heap, r.shown);
    printf("    shown: %.*s\n", (int)shown.bytes, shown.ptr);
    printf("    checks: %d\n", (int)r.checks);
    PURR_CHECK(r.checks == 27);
    PURR_CHECK(r.passed == r.checks);
    PURR_CHECK(purr_scratch_mark() == 0);
}

// Churning the nested lists for a while takes no more memory: removed and
// cleared elements let their lists go, and the heap hands their blocks out again.
PURR_TEST(nested_lists_reuse_their_memory)
{
    purr_world_init(&world, 1.0f);
    grid_entity = purr_entity_in_slot(&world.entities, 1);
    for (int i = 0; i < 60; i++) purr_world_tick(&world);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 400; i++) purr_world_tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) == used);
}

PURR_TEST(nested_snapshot_and_repeat)
{
    purr_world_init(&world, 1.0f);
    grid_entity = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    purr_world_copy(&copy, &world);
    for (int i = 0; i < 12; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
    }
    PURR_CHECK(same(&world, &copy));
    purr_world_free(&copy);
}

// The world as bytes and back: the same lists in the same blocks.
PURR_TEST(nested_pack_and_unpack)
{
    purr_world_init(&world, 1.0f);
    grid_entity = purr_entity_in_slot(&world.entities, 1);
    for (int i = 0; i < 9; i++) purr_world_tick(&world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&world, bytes, size);
    memset(&copy, 0, sizeof copy);
    PURR_REQUIRE(purr_world_unpack(&copy, bytes, size));
    free(bytes);
    PURR_CHECK(same(&world, &copy));
    for (int i = 0; i < 5; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
    }
    PURR_CHECK(same(&world, &copy));
    purr_world_free(&copy);
}

// The same bytes on every platform: the hash after a while of churn.
PURR_TEST(nested_crossplatform_hash)
{
    purr_world_init(&world, 1.0f);
    grid_entity = purr_entity_in_slot(&world.entities, 1);
    for (int i = 0; i < 30; i++) purr_world_tick(&world);
    const uint64_t hash = purr_world_hash(&world);
    printf("    hash: %llu\n", (unsigned long long)hash);
    PURR_CHECK(hash == NESTED_HASH);
}

// A view reads nested lists of the world it draws, and of the one the server
// confirmed, where their elements come as copies whose lists say which heap
// they're in.
PURR_TEST(nested_views_read_both_worlds)
{
    purr_world_init(&world, 1.0f);
    grid_entity = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    purr_world_tick(&world); // Checks it: [[0, 2], [1, 3, 9]], and two bags of 3 and 1 parts
    purr_world_copy(&copy, &world);
    for (int i = 0; i < 3; i++) purr_world_tick(&world); // The confirmed world stays a few ticks behind
    purr_local_init(&local);
    purr_views views = {0};
    purr_frame(&world, NULL, 1.0f, &copy, NULL, 1.0f, &local, &views);
    const Mirror m = local.Mirror;
    // The drawn world's rows, with what Churn added, and the confirmed world's as it was after the first tick: [[0, 2], [1, 3, 9]]
    printf("    seen %d, verified %d\n", (int)m.seenInView, (int)m.verifiedTotal);
    printf("    confirmed rows %d, first %d, bags %d\n", (int)m.confirmedRows, (int)m.confirmedFirst, (int)m.confirmedBags);
    PURR_CHECK(m.seenInView > 15);
    PURR_CHECK(m.verifiedTotal == 15 + 3 + 1);
    PURR_CHECK(m.confirmedRows == 2 && m.confirmedFirst == 2 && m.confirmedBags == 2);
    PURR_CHECK(purr_list_read_count(&local.heap, m.rows) >= 2);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_local_free(&local);
    purr_world_free(&copy);
}
