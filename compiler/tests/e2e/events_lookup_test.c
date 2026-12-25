#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static void operation(purr_world *w, const int32_t op, const purr_entity target)
{
    w->Cases.operation = op;
    w->Cases.target = target;
    purr_world_tick(w);
}

PURR_TEST(events_lookup_validates_handles_and_other_archetypes)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    operation(&w, 1, w.Cases.first);
    operation(&w, 1, w.Cases.second);
    operation(&w, 1, w.Cases.gapped); // A gap in indices must use the actual row.
    PURR_CHECK(purr_get_Health(&w, w.Cases.first).value == 93);
    PURR_CHECK(purr_get_Health(&w, w.Cases.second).value == 93);
    PURR_CHECK(purr_get_Health(&w, w.Cases.gapped).value == 93);
    operation(&w, 1, w.Cases.other); // Live, but no Health: global handler still runs.
    operation(&w, 7, (purr_entity){0}); // World event: global handler still runs.
    PURR_CHECK(w.Cases.hits == 5);
    operation(&w, 1, (purr_entity){UINT32_MAX, 1});
    operation(&w, 1, (purr_entity){w.Cases.first.birth, w.Cases.first.lineage ^ UINT64_C(2)});
    PURR_CHECK(w.Cases.hits == 5);
    purr_world_free(&w);
}

PURR_TEST(events_lookup_falls_back_after_swapping_the_first_row)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    const purr_entity gone = w.Cases.first;
    operation(&w, 2, (purr_entity){0}); // Last Health moves to row zero.
    operation(&w, 1, w.Cases.second);
    operation(&w, 1, w.Cases.gapped);
    operation(&w, 1, gone);
    PURR_CHECK(purr_get_Health(&w, w.Cases.second).value == 93);
    PURR_CHECK(purr_get_Health(&w, w.Cases.gapped).value == 93);
    PURR_CHECK(w.Cases.hits == 2);
    purr_world_free(&w);
}

PURR_TEST(events_lookup_checks_reused_generations_and_pending_spawns)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    const purr_entity gone = w.Cases.last;
    operation(&w, 9, (purr_entity){0}); // Remove the gapped last row first.
    operation(&w, 3, (purr_entity){0});
    operation(&w, 4, (purr_entity){0}); // Spawn and Hit are applied in queue order.
    PURR_REQUIRE(!purr_entity_equal(w.Cases.fresh, gone));
    PURR_REQUIRE(!purr_entity_alive(&w.entities, gone));
    PURR_CHECK(purr_get_Health(&w, w.Cases.fresh).value == 97);
    operation(&w, 1, gone);
    PURR_CHECK(w.Cases.hits == 1);
    operation(&w, 1, w.Cases.fresh);
    PURR_CHECK(purr_get_Health(&w, w.Cases.fresh).value == 90);
    PURR_CHECK(w.Cases.hits == 2);
    purr_world_free(&w);
}

PURR_TEST(events_lookup_handles_archetype_moves_and_an_empty_candidate_table)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    operation(&w, 5, w.Cases.second);
    PURR_CHECK(purr_has_Blocked(&w, w.Cases.second));
    PURR_CHECK(purr_get_Health(&w, w.Cases.second).value == 100);
    PURR_CHECK(w.Cases.hits == 1); // The live excluded target reaches the global handler.
    operation(&w, 6, w.Cases.second);
    PURR_CHECK(!purr_has_Blocked(&w, w.Cases.second));
    PURR_CHECK(purr_get_Health(&w, w.Cases.second).value == 89);
    PURR_CHECK(w.Cases.hits == 2);
    operation(&w, 8, (purr_entity){0});
    operation(&w, 7, (purr_entity){0});
    operation(&w, 1, w.Cases.second);
    PURR_CHECK(w.Cases.hits == 3);
    purr_world_free(&w);
}

PURR_TEST(events_lookup_keeps_snapshots_and_unpacked_worlds_consistent)
{
    purr_world w = {0}, copy = {0}, back = {0};
    purr_world_init(&w, 1.0f);
    purr_world_copy(&copy, &w);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_world_pack(&w, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    const uint64_t old_hash = purr_world_hash(&copy);
    operation(&w, 1, w.Cases.first);
    PURR_CHECK(purr_world_hash(&copy) == old_hash); // Writing through the probe still owns its pages.
    operation(&copy, 1, copy.Cases.first);
    operation(&back, 1, back.Cases.first);
    PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&copy));
    PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&back));
    purr_world_free(&back);
    purr_world_free(&copy);
    purr_world_free(&w);
}
