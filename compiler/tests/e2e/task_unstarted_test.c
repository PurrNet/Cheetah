// Tasks' handles in a game with nothing that starts one (task_unstarted.purr): it builds, whole and with its code
// split, its default handles never take a slot, and a copy and a world made from its bytes go on as it does.

#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world, copy, packed;

PURR_TEST(task_unstarted_runs_copies_and_packs)
{
    purr_world_init(&world, 1.0f);
    purr_world_init(&copy, 1.0f);
    purr_world_init(&packed, 1.0f);
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&packed, bytes, size));
    free(bytes);
    for (int i = 0; i < 8; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
        purr_world_tick(&packed);
        PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
        PURR_CHECK(purr_world_hash(&packed) == purr_world_hash(&world));
    }
    PURR_CHECK(world.Held.ticks == 10);
    PURR_CHECK(world.Held.cancelled == 1);
    PURR_CHECK(purr_list_count(world.purr_match_task_slots.slots) == 0);
    purr_world_free(&world);
    purr_world_free(&copy);
    purr_world_free(&packed);
}
