#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world, before, again;

int32_t ScratchMark(void) { return (int32_t)purr_scratch_mark(); }

// Each tick is run a second time from a copy of the world before it, as a rollback does: a list a component has from a
// kept value is its own, in every copy of the world
PURR_TEST(a_value_kept_with_lists_in_it_has_its_own)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int tick = 0; tick < 16; tick++) {
        purr_world_copy(&before, &world);
        const uint64_t hash = purr_world_hash(&before);
        purr_world_tick(&world);
        PURR_CHECK(purr_world_hash(&before) == hash);
        purr_world_copy(&again, &before);
        purr_world_tick(&again);
        PURR_CHECK(purr_world_hash(&again) == purr_world_hash(&world));
    }
    for (int i = 0; i < purr_list_count(world.Results.wrong); i++) {
        printf("    check %d is wrong\n", *(const int32_t *)purr_list_at(world.Results.wrong, i, sizeof(int32_t)));
    }
    PURR_CHECK(purr_list_count(world.Results.wrong) == 0);
    PURR_CHECK(world.Results.checks == 61);
    PURR_CHECK(world.Results.borrowed == 0);
    PURR_CHECK(world.Results.waited == 1);
    purr_world_free(&world);
    purr_world_free(&before);
    purr_world_free(&again);
}
