#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_prefabs)
{
    static purr_world world;
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    const T *const t = &world.T;
    PURR_CHECK(t->shelves == 2);
    PURR_CHECK(t->a == 3 && t->b == 3 && t->stock == 3 && t->rackA == 3);
    PURR_CHECK(t->base == 5 && t->rackBase == 5);
    PURR_CHECK(t->own == 6); // Each entity's own
    PURR_CHECK(t->t == 41);
    PURR_CHECK(t->cell == 21 && t->cells == 21);
    PURR_CHECK(t->alone == 2 && t->beside == 13 && t->side == 23 && t->arm == 23 && t->none == 3 && t->all == 1023);
    purr_world_free(&world);
}
