#include "game.h"
#include "purr_test.h"

PURR_TEST(scene_lifetime_keeps_authored_roots_at_both_spawn_events)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    PURR_CHECK(purr_entity_alive(&w.entities, w.Probe.container));
    PURR_CHECK(purr_entity_equal(w.Probe.earlyParent, w.Probe.container));
    PURR_CHECK(purr_entity_equal(w.Probe.lateParent, w.Probe.container));
    w.Probe.replace = true;
    purr_world_tick(&w);
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Probe.container));
    PURR_CHECK(purr_entity_alive(&w.entities, w.Probe.early));
    PURR_CHECK(purr_entity_alive(&w.entities, w.Probe.late));
    purr_world_free(&w);
}

PURR_TEST(scene_lifetime_replaces_a_read_only_spawners_car)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_player_joined(&w, purr_player_from_index(0));
    purr_world_tick(&w);
    const purr_entity lobby = w.Probe.lobbyCar;
    PURR_CHECK(w.Probe.made == 1 && purr_entity_alive(&w.entities, lobby));
    w.Probe.replace = true;
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.destroyed == 1 && !purr_entity_alive(&w.entities, lobby));
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.made == 2 && w.Probe.destroyed == 1);
    PURR_CHECK(!purr_entity_equal(lobby, w.Probe.raceCar));
    PURR_CHECK(purr_entity_alive(&w.entities, w.Probe.raceCar));
    purr_world_free(&w);
}
