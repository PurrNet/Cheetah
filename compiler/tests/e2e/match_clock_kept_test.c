#include "game.h"
#include "purr_test.h"

PURR_TEST(a_fixed_step_systems_kept_rows_wait_for_the_step)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 50.0f);
    for (int i = 0; i < 41; i++) purr_world_tick(&world);
    int needed = 0, steps = 0;
    bool same = true;
    for (uint32_t slot = 1; slot < purr_entity_slots_used(&world.entities); slot++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, slot);
        if (!purr_has_Item(&world, e)) continue;
        const Item item = purr_get_Item(&world, e);
        if (item.ordinal % 97 != 0) {
            same &= item.stepped == 0 && item.gated == 0;
            continue;
        }
        if (!needed++) steps = item.stepped;
        same &= item.stepped == steps && item.gated == item.stepped;
    }
    PURR_CHECK(same && needed == 22);
    PURR_CHECK(steps == 10 || steps == 11); // One tick in four, after the first
    purr_world_free(&world);
}
