#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Main is slot 0; Setup spawns bodies 0..5 in slots 1..6.
static purr_entity body(const int id)
{
    return purr_entity_in_slot(&world.entities, (uint32_t)id + 1u);
}

static uint32_t archetype_of(const purr_world *w, const int id)
{
    return purr_entity_location(&w->entities, body(id)).archetype;
}

static void ticks(purr_world *w, const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

PURR_TEST(tags_move_entities_and_sparse_ones_do_not)
{
    purr_world_init(&world, 1.0f);
    const uint32_t awake = archetype_of(&world, 0);
    for (int id = 1; id < 6; id++) PURR_CHECK(archetype_of(&world, id) == awake);

    // Tick 0 steps everyone; tick 1 steps again, then puts the even ones to sleep
    ticks(&world, 2);
    const uint32_t asleep = archetype_of(&world, 0);
    PURR_CHECK(asleep != awake);
    for (int id = 0; id < 6; id++) {
        PURR_CHECK(purr_has_Sleeping(&world, body(id)) == (id % 2 == 0));
        PURR_CHECK(purr_has_Drowsy(&world, body(id)) == (id % 2 == 1));
        // Drowsy is a presence bit: the odd ones stay where they were
        PURR_CHECK(archetype_of(&world, id) == (id % 2 == 0 ? asleep : awake));
        PURR_CHECK(purr_get_Body(&world, body(id)).id == id && purr_get_Body(&world, body(id)).steps == 2);
    }

    // Ticks 2 and 3: sleepers nap instead of stepping, and wake at the end of tick 3
    ticks(&world, 2);
    for (int id = 0; id < 6; id++) {
        const Body b = purr_get_Body(&world, body(id));
        PURR_CHECK(b.id == id);
        PURR_CHECK(b.steps == (id % 2 == 0 ? 2 : 4));
        PURR_CHECK(b.naps == (id % 2 == 0 ? 2 : 0));
        PURR_CHECK(!purr_has_Sleeping(&world, body(id)) && !purr_has_Drowsy(&world, body(id)));
        PURR_CHECK(archetype_of(&world, id) == awake);
    }

    // Tick 4: all awake again
    ticks(&world, 1);
    for (int id = 0; id < 6; id++) PURR_CHECK(purr_get_Body(&world, body(id)).steps == (id % 2 == 0 ? 3 : 5));
    PURR_CHECK(purr_world_entity_count(&world) == 7);
    purr_world_free(&world);
}

// A snapshot and a packed copy taken while bodies sleep play on to the same world.
PURR_TEST(moved_tags_survive_snapshots_and_packing)
{
    purr_world_init(&world, 1.0f);
    ticks(&world, 2);
    purr_world copy = {0}, back = {0};
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&world));
    PURR_CHECK(purr_has_Sleeping(&back, body(2)) && archetype_of(&back, 2) == archetype_of(&world, 2));

    const uint64_t kept = purr_world_hash(&copy);
    ticks(&world, 3);
    PURR_CHECK(purr_world_hash(&copy) == kept); // The snapshot keeps its sleepers
    PURR_CHECK(purr_has_Sleeping(&copy, body(4)));
    ticks(&copy, 3);
    ticks(&back, 3);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&world));
    PURR_CHECK(!purr_has_Sleeping(&copy, body(4)) && purr_get_Body(&copy, body(4)).naps == 2);
    purr_world_free(&back);
    purr_world_free(&copy);
    purr_world_free(&world);
}
