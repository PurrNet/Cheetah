#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(entity_order_the_older_is_the_lesser)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    int seen = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Made(&world, e)) continue;
        const Made made = purr_get_Made(&world, e);
        PURR_CHECK(made.answers == (made.number < 2 ? 11 : made.number == 2 ? 1010 : 1100));
        seen++;
    }
    PURR_CHECK(seen == 7);
    purr_world_free(&world);
}
