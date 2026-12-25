#include "game.h"
#include "purr_test.h"

PURR_TEST(rows_are_what_their_entities_hold_now)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    while (purr_list_count(world.Said.all) < 6) purr_world_tick(&world);
    const int32_t all[] = {0, 15, 3, 45, 5, 7};
    PURR_CHECK(purr_list_count(world.Said.all) == 6);
    for (int i = 0; i < 6; i++) PURR_CHECK(*(const int32_t *)purr_list_at(world.Said.all, i, sizeof(int32_t)) == all[i]);
    purr_world_free(&world);
}
