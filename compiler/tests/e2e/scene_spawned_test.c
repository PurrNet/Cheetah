#include "game.h"
#include "purr_test.h"

// scene_spawned.purr says what each handler counts.

static purr_world world;
static purr_views views;

static void frame(const purr_view_worlds view, purr_local *local, purr_event_log *events)
{
    purr_local_events(local, events);
    purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, local, &views);
}

PURR_TEST(scene_objects_hear_spawned_at_the_match_start)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Log.early == 3);
    PURR_CHECK(world.Log.late == 3);
    purr_world_free(&world);
}

PURR_TEST(scene_objects_hear_spawned_in_a_later_tick)
{
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(world.Log.laterEarly == 1);
    PURR_CHECK(world.Log.laterLate == 1);
    PURR_CHECK(world.Log.late == 3);
    purr_world_free(&world);
}

// Host's own player in a session: hears local Spawned (predicted and verified) for surviving objects
// in the start scene (lamps 1 and 3; lamp 2 destroyed itself in Spawned) AND for objects in a scene
// loaded in a later tick (lamp 4).
PURR_TEST(session_host_hears_local_spawned_for_start_and_later_scenes)
{
    static purr_local own;
    purr_local_init(&own);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60});
    double at = 0.0;
    purr_session_events(s);
    purr_session_start(s, NULL, at);
    for (int i = 0; i < 60; i++) {
        at += 0.02;
        purr_session_update(s, at);
        frame(purr_session_view(s), &own, purr_session_events(s));
    }
    const int kept = (1 << 1) | (1 << 3);
    PURR_CHECK(own.Heard.startSpawned == kept);
    PURR_CHECK(own.Heard.startSpawnedCount == 2);
    PURR_CHECK(own.Heard.startVerified == kept);
    PURR_CHECK(own.Heard.laterSpawned == (1 << 4));
    PURR_CHECK(own.Heard.laterVerified == (1 << 4));
    purr_session_destroy(s);
    purr_local_free(&own);
}
