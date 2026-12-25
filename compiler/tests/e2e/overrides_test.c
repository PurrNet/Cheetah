#include "game.h"
#include "purr_test.h"
#include "shown_test.h"

// virtual and override (overrides/game.purr with package Expansion): each
// override runs in the place of what it replaced, and what was replaced, which
// counts itself in `replaced`, never does.

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;

static purr_entity body;
static purr_entity unit;

static void start(void)
{
    purr_world_init(&world, 1.0f);
    unit = purr_entity_in_slot(&world.entities, 2);
    body = purr_entity_in_slot(&world.entities, 1);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
}

static void frame(void)
{
    shown_reset();
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
}

PURR_TEST(overrides_systems_run_where_what_they_replace_did)
{
    start();
    purr_world_tick(&world);
    // One, Two's override (7), Three, Four's override (9), which keeps Four's [After(Three)], and Five, which
    // names Two. The package's files compile first: an override where it's written would have run first
    PURR_CHECK(world.Combat_Log.order == 17395);
    // The package's P1, the game's override of P2 (8), P3
    PURR_CHECK(world.Expansion_Trace.order == 183);
    PURR_CHECK(world.Combat_Log.replaced == 0 && world.Expansion_Trace.replaced == 0);
    // A per-entity system's override runs for its entities
    PURR_CHECK(purr_get_Combat_Body(&world, body).x == 2.0f);
    // A hook with nothing in it, which the game filled in
    PURR_CHECK(world.Expansion_Trace.hooked == 1);
}

PURR_TEST(overrides_functions_and_methods_are_what_callers_call)
{
    start();
    purr_world_tick(&world);
    PURR_CHECK(world.Combat_Log.damage == 108.0f);  // 4 * 2 + 100, not 8
    PURR_CHECK(world.Combat_Log.weak == 112.0f);    // The override's default, 3: 4 * 3 + 100
    PURR_CHECK(world.Combat_Log.leveled == 30.0f);  // The Damage that shares the name, which nothing replaced
    PURR_CHECK(world.Expansion_Trace.bonus == 5);   // The package's Bonus, which the game replaced
    const Combat_Unit u = purr_get_Combat_Unit(&world, unit);
    PURR_CHECK(u.reach == 7); // A component's method
    // Strike, which isn't virtual, calls the overrides: Hurt takes twice the 30, and 40 is dead to IsDead
    PURR_CHECK(world.Combat_Log.dead == 1);
    PURR_CHECK(world.Combat_Log.rested == 2); // The handler of its name and parameters for another event, as written
    // ...then the handler's override, at the tick's end: 40 - 5 * 3
    PURR_CHECK(u.stats.health == 25.0f);
    PURR_CHECK(world.Combat_Log.replaced == 0);
}

PURR_TEST(overrides_a_task_is_the_overrides)
{
    start();
    PURR_CHECK(world.purr_tasks_function_Combat_Later.count == 1); // Started as Main loaded
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(world.Combat_Log.later == 0); // It waits two ticks, where what it replaced waited one
    purr_world_tick(&world);
    PURR_CHECK(world.Combat_Log.later == 1 && world.purr_tasks_function_Combat_Later.count == 0);
    PURR_CHECK(world.Combat_Log.replaced == 0);
}

PURR_TEST(overrides_a_commands_handler)
{
    start();
    local.Combat_Hud.buy = true;
    frame();
    uint32_t size = 0;
    const uint8_t *bytes = purr_local_command(&local, 0, &size);
    PURR_REQUIRE(bytes && size > 0 && purr_game_api.check_command(bytes, size, NULL));
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(world.Combat_Log.bought == 103);
    PURR_CHECK(world.Combat_Log.replaced == 0);
}

PURR_TEST(overrides_views_and_local_handlers)
{
    start();
    purr_event_log events = {0};
    purr_world_tick_events(&world, NULL, &events);
    purr_local_events(&local, &events);
    frame();
    PURR_CHECK(local.Combat_Hud.shown == 1);  // The view's override, for the one Body
    PURR_CHECK(local.Combat_Hud.heard == 50); // The local handler's, of the tick's Hit: 5 * 10
    PURR_CHECK(local.Combat_Hud.replaced == 0);
    // What the view's override shows: a circle of radius 2
    bool showed = false;
    for (uint32_t i = 0; i < shown_count; i++) {
        if (shown[i].kind == SHOWN_CIRCLE) showed |= shown[i].b.x == 2.0f;
    }
    PURR_CHECK(showed);
    purr_event_log_free(&events);
}

PURR_TEST(overrides_replaced_code_is_not_in_the_build)
{
    start();
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    // Two, as written, spawned a Ghost each tick: nothing has one, and only the two Setup spawned are there
    // beside Main's own entity
    PURR_CHECK(purr_world_entity_count(&world) == 3);
    PURR_CHECK(world.Combat_Log.replaced == 0 && world.Expansion_Trace.replaced == 0);
}
