#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world snapshot;
static purr_world unpacked;

static Big big_in(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        if (purr_has_Big(w, purr_entity_in_slot(&w->entities, i))) return purr_get_Big(w, purr_entity_in_slot(&w->entities, i));
    }
    return (Big){0};
}

static bool results_in(const purr_world *w, Results *r)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        if (!purr_has_Results(w, purr_entity_in_slot(&w->entities, i))) continue;
        *r = purr_get_Results(w, purr_entity_in_slot(&w->entities, i));
        return true;
    }
    return false;
}

static int32_t cell_id(const purr_world *w, const int32_t i)
{
    const Cell *c = purr_list_read(&w->heap, big_in(w).cells, i, sizeof(Cell));
    return c ? c->id : -1;
}

PURR_TEST(lists_big_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    Results r;
    PURR_REQUIRE(results_in(&world, &r));
    if (r.firstFailure) printf("    check %d failed\n", (int)r.firstFailure);
    PURR_CHECK(r.checks == 22);
    PURR_CHECK(r.passed == r.checks);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
}

// Changing one element of a big list leaves a snapshot as it was, and copies
// only the chunk the element is in.
PURR_TEST(lists_big_snapshots_share_chunks)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    const int32_t id = cell_id(&world, 1500);
    purr_world_tick(&world);
    PURR_CHECK(cell_id(&world, 1500) == id + 1);
    PURR_CHECK(cell_id(&snapshot, 1500) == id);
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    PURR_CHECK(purr_world_hash(&world) != before);

    PURR_REQUIRE(purr_heaps_pages(&world.heap) == purr_heaps_pages(&snapshot.heap));
    const uint32_t different = purr_heaps_pages_apart(&world.heap, &snapshot.heap);
    PURR_CHECK(different == 1);
    purr_world_free(&world);
    purr_world_free(&snapshot);
}

// A world with lists in chunks packs and unpacks into the same world.
PURR_TEST(lists_big_pack_and_unpack)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&unpacked, bytes, size));
    PURR_CHECK(purr_world_hash(&unpacked) == purr_world_hash(&world));
    PURR_CHECK(cell_id(&unpacked, 1999) == 1999);
    purr_world_tick(&world);
    purr_world_tick(&unpacked);
    PURR_CHECK(purr_world_hash(&unpacked) == purr_world_hash(&world));
    free(bytes);
    purr_world_free(&world);
    purr_world_free(&unpacked);
}
