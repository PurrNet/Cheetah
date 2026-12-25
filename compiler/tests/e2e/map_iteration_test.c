#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static bool sequence(purr_heaps *heap, const purr_list list, const int32_t *expected, const int32_t count)
{
    purr_text_use(heap, NULL);
    if (purr_list_count(list) != count) return false;
    for (int32_t i = 0; i < count; i++) {
        const int32_t *value = purr_list_at(list, i, sizeof *value);
        if (!value || *value != expected[i]) return false;
    }
    return true;
}

PURR_TEST(map_iteration_follows_insertions_through_compaction)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    const int32_t added[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 100};
    const int32_t reinserted[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 8};
    const int32_t cleared[] = {0, 99};
    const int32_t outer[] = {0, 9, 10, 11, 100};
    PURR_CHECK(sequence(&world.heap, world.Iteration.mapSeen, added, 13));
    PURR_CHECK(sequence(&world.heap, world.Iteration.setSeen, added, 13));
    PURR_CHECK(sequence(&world.heap, world.Iteration.clearedSeen, cleared, 2));
    PURR_CHECK(sequence(&world.heap, world.Iteration.reinsertedSeen, reinserted, 13));
    PURR_CHECK(sequence(&world.heap, world.Iteration.innerSeen, added, 13));
    PURR_CHECK(sequence(&world.heap, world.Iteration.outerSeen, outer, 5));
    PURR_CHECK(world.Iteration.values.live == 4 && world.Iteration.keys.live == 4);
    purr_world_free(&world);
}

PURR_TEST(map_iteration_resumes_after_another_system_compacts)
{
    purr_world world = {0};
    purr_world snapshot = {0};
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(!world.Waiting.mapDone && !world.Waiting.setDone);
    purr_world_copy(&snapshot, &world);
    const uint64_t kept = purr_world_hash(&snapshot);
    for (int i = 0; i < 7; i++) {
        purr_world_tick(&world);
        PURR_CHECK(purr_world_hash(&snapshot) == kept);
    }
    const int32_t expected[] = {0, 9, 10, 11, 100};
    PURR_CHECK(world.Waiting.mapDone && world.Waiting.setDone);
    PURR_CHECK(sequence(&world.heap, world.Waiting.mapSeen, expected, 5));
    PURR_CHECK(sequence(&world.heap, world.Waiting.setSeen, expected, 5));

    const uint32_t size = purr_world_pack(&snapshot, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&snapshot, bytes, size);
    purr_world restored = {0};
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    for (int i = 0; i < 7; i++) purr_world_tick(&restored);
    PURR_CHECK(purr_world_hash(&restored) == purr_world_hash(&world));
    PURR_CHECK(sequence(&restored.heap, restored.Waiting.mapSeen, expected, 5));
    PURR_CHECK(sequence(&restored.heap, restored.Waiting.setSeen, expected, 5));
    purr_world_free(&restored);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
