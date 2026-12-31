#include <stdio.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(rows_are_what_their_entities_hold_now)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    while (purr_list_count(world.Said.all) < 10) purr_world_tick(&world);
    const int32_t all[] = {0, 15, 2, 2, 3, 45, 8, 5, 5, 7};
    PURR_CHECK(purr_list_count(world.Said.all) == 10);
    for (int i = 0; i < 10; i++) PURR_CHECK(*(const int32_t *)purr_list_at(world.Said.all, i, sizeof(int32_t)) == all[i]);
    const int32_t lost[] = {10, 8, 10, 6, 10, 4, 10, 2};
    PURR_CHECK(purr_list_count(world.Lost.all) == 8);
    for (int i = 0; i < 8; i++) {
        const int32_t is = *(const int32_t *)purr_list_at(world.Lost.all, i, sizeof(int32_t));
        if (is != lost[i]) printf("  lost %d says %d, not %d\n", i, is, lost[i]);
        PURR_CHECK(is == lost[i]);
    }
    for (int i = 0; i < purr_list_count(world.Asked.wrong); i++) {
        printf("  asked %d is wrong\n", *(const int32_t *)purr_list_at(world.Asked.wrong, i, sizeof(int32_t)));
    }
    PURR_CHECK(purr_list_count(world.Asked.wrong) == 0);
    PURR_CHECK(world.Asked.right > 0);
    purr_world_free(&world);
}
