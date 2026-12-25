#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

// What the view handed over last, and how many times
static Values shown_values;
static int shown_times;

void ShowValues(const Values values)
{
    shown_values = values;
    shown_times++;
}

PURR_TEST(prototype_nested_foreach_and_widened_literals)
{
    purr_world world = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&world);
    for (int frame = 0; frame < 3; frame++) {
        shown_values = (Values){0};
        shown_times = 0;
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Art.checks == 13);
        PURR_CHECK(local.Art.passed == local.Art.checks);
        PURR_REQUIRE(shown_times == 1);
        PURR_CHECK(shown_values.positive == 1.0f && shown_values.negative == -1.0f);
        PURR_CHECK(purr_world_hash(&world) == hash);
        PURR_CHECK(purr_scratch_mark() == 0);
    }
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(prototype_nested_foreach_waits_and_replays)
{
    purr_world world = {0};
    purr_world snapshot = {0};
    purr_world restored = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(!world.Waiting.done);
    purr_world_copy(&snapshot, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    for (int tick = 0; tick < 10; tick++) {
        purr_world_tick(&world);
        purr_world_tick(&snapshot);
        purr_world_tick(&restored);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&snapshot));
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&restored));
    }
    PURR_CHECK(world.Waiting.done);
    PURR_CHECK(world.Waiting.sum == 36);
    PURR_CHECK(world.Waiting.index == 1);
    purr_world_free(&snapshot);
    purr_world_free(&restored);
    purr_world_free(&world);
}
