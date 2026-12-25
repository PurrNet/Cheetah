#include "game.h"
#include "purr_test.h"

PURR_TEST(unity_level_spawns_in_order_with_forward_references)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    PURR_CHECK(!w.Probe.invalid);
    PURR_CHECK(w.Probe.count == 1100);
    PURR_CHECK(w.Probe.links == 44);
    PURR_CHECK(purr_get_Settings(&w, w.Probe.root).laps == 3);
    w.Probe.unload = true;
    purr_world_tick(&w);
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Probe.root));
    purr_world_free(&w);
}
