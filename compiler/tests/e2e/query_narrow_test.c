#include <stdlib.h>
#include "game.h"
#include "entity_order_test.h"
#include "purr_test.h"

static uint32_t whole_calls;

int32_t CheckWhole(const Wide value)
{
    whole_calls++;
    if (value.index < 0 || value.index >= 3000
        || value.position.x != (float)(value.index % 16)
        || value.position.y != (float)(-1000 - value.index)
        || value.position.z != (float)(value.index % 7)) return 0;
    for (int k = 0; k < 84; k++)
        if (value.payload.at[k] != (float)(value.index * 100 + k)) return 0;
    return 1;
}

static uint32_t keys(purr_world *world, entity_order_value *out)
{
    uint32_t count = 0;
    for (uint32_t slot = 0; slot < world->entities.next_unused; slot++) {
        const purr_entity entity = purr_entity_in_slot(&world->entities, slot);
        if (!purr_has_Wide(world, entity)) continue;
        if (count == 3000u) return 0;
        out[count++] = (entity_order_value){entity, purr_get_Wide(world, entity).index};
    }
    qsort(out, count, sizeof *out, entity_order_compare);
    return count;
}

PURR_TEST(query_narrow_reads_swizzles_and_entity_only_bindings_in_snapshots)
{
    static purr_world world, snapshot, replay;
    purr_world_init(&world, 1.0f);
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    purr_world_tick(&world);
    float expected = 0;
    for (int i = 0; i < 3000; i++) expected += (float)(i % 16 + i % 7);
    PURR_CHECK(world.Probe.sum == 24.0f * expected);
    PURR_CHECK(world.Probe.zeroDemand == 1000);
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    purr_world_copy(&replay, &snapshot);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    purr_world_free(&replay);
    PURR_REQUIRE(purr_world_unpack(&replay, bytes, size));
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    free(bytes);
    purr_world_free(&replay);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}

PURR_TEST(query_narrow_whole_values_retain_every_lane_for_c)
{
    static purr_world world, snapshot;
    purr_world_init(&world, 1.0f);
    entity_order_value *order = malloc(3000u * sizeof *order);
    PURR_REQUIRE(order && keys(&world, order) == 3000u);
    for (uint32_t i = 0; i < 3000u; i++) {
        Wide value = purr_get_Wide(&world, order[i].key);
        for (int k = 0; k < 84; k++) value.payload.at[k] = (float)(value.index * 100 + k);
        PURR_REQUIRE(purr_set_Wide(&world, order[i].key, value));
    }
    world.Probe.whole = true;
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    whole_calls = 0;
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.wholeSum == 3000 && whole_calls == 3000u);
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    free(order);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}

PURR_TEST(query_narrow_live_set_refreshes_values_and_preserves_other_cached_columns)
{
    static purr_world world, snapshot;
    purr_world_init(&world, 1.0f);
    entity_order_value *order = malloc(3000u * sizeof *order);
    PURR_REQUIRE(order && keys(&world, order) == 3000u);
    world.Probe.repeats = 0;
    world.Probe.live = true;
    world.Probe.target = order[2999].key;
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    purr_world_tick(&world);
    // Every earlier source updates the last logical row before it is read.
    PURR_CHECK(world.Probe.observed == 999.0f + 777.0f);
    PURR_CHECK(world.Probe.markerSum == 3000 * 2999 / 2);
    for (uint32_t i = 0; i < 3000u; i++) {
        PURR_CHECK(purr_get_Auxiliary(&world, order[i].key).value == order[i].value + 1);
        PURR_CHECK(purr_get_Marker(&world, order[i].key).value == order[i].value);
    }
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    PURR_CHECK(purr_get_Wide(&world, order[2999].key).position.y == (float)(-1000 - order[2999].value));
    free(order);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
