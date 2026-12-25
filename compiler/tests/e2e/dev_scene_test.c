#include <string.h>

#include "game.h"
#include "purr_test.h"

// Built with --scene "Battle { side = 100, alone = true }" (dev_scene) or --scene Battle (dev_scene_named): the match
// starts in the dev scene, with those fields or its defaults, and Main never loads.

PURR_TEST(dev_scene_starts)
{
    static purr_world world;
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const Started *s = &world.Started;
    PURR_CHECK(s->mains == 0);
    PURR_CHECK(s->battles == 1);
#ifdef NAMED_ONLY
    PURR_CHECK(s->side == 500 && !s->alone); // Its defaults
#else
    PURR_CHECK(s->side == 100 && s->alone);
#endif
    uint32_t soldiers = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        if (purr_has_Soldier(&world, purr_entity_in_slot(&world.entities, i))) soldiers++;
    }
    PURR_CHECK(soldiers == (uint32_t)(s->side / 50));
    purr_world_free(&world);
}
