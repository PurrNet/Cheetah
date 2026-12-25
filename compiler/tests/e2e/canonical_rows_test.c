#include <string.h>
#include "game.h"
#include "purr_test.h"
void canonical_c_reset(void);
int canonical_c_unordered(void);

static void check_rows(const purr_world *w, int writes)
{
    int count = 0, sum = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity key = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Cell(w, key)) continue;
        const Cell cell = purr_get_Cell(w, key);
        if (cell.number >= 2984 && cell.number % 2) PURR_CHECK(purr_get_Prefix(w, key).value == cell.number);
        PURR_CHECK(cell.purrWrites == writes && cell.cWrites == writes);
        PURR_CHECK(cell.untouched.x == 1 && cell.untouched.y == 2 && cell.untouched.z == 3);
        PURR_CHECK(purr_entity_is_null(cell.reference) && cell.marked);
        Cell expected;
        memset(&expected, 0, sizeof expected);
        expected.number = cell.number;
        expected.purrWrites = expected.cWrites = writes;
        expected.untouched = (purr_float3){1, 2, 3};
        expected.marked = true;
        PURR_CHECK(memcmp(&cell, &expected, sizeof cell) == 0);
        count++; sum += cell.number;
    }
    PURR_CHECK(count == 3000 && sum == 4498500);
}
PURR_TEST(canonical_partial_runs_preserve_other_rows_and_shared_snapshots)
{
    purr_world world = {0}, snapshot = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    int inversions = 0;
    purr_entity previous = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Cell(&world, e)) continue;
        if (purr_entity_compare(previous, e) > 0) inversions++;
        previous = e;
    }
    PURR_CHECK(inversions > 32);
    for (int tick = 1; tick <= 4; tick++) {
        purr_world_copy(&snapshot, &world);
        const uint64_t snapshot_hash = purr_world_hash(&snapshot);
        canonical_c_reset();
        purr_world_tick(&world);
        PURR_CHECK(canonical_c_unordered() == 0);
        check_rows(&world, tick);
        check_rows(&snapshot, tick - 1);
        PURR_CHECK(purr_world_hash(&snapshot) == snapshot_hash);
        PURR_CHECK(snapshot.Order.writes == 3000 * (tick - 1));
        PURR_CHECK(world.Order.writes == 3000 * tick);
    }
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
