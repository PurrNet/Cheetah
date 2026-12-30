// A state machine as a single-player game writes one, a class a state (compiler/csharp/tests/data-states, whose lowered
// Purr this is, with data_states_heard.purr, which keeps what each [ViewCall] was for). Every number is from the C#:
// the guard sees a player, so its Patrol gives way to Chase at its first tick, and Chase to Patrol once it has run for
// more than a second; Enter sets the speed to 6 and plays the alarm 3 times, Exit sets it to 0. A Bell rings the same
// guard's alarm once a tick.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

enum { PATROL = 1, CHASE = 2, CYCLES = 3 };

static purr_world world;
static purr_local local;
static purr_views views;

static purr_entity find(purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Guard(w, e)) return e;
    }
    return (purr_entity){0};
}

static void tick(void)
{
    purr_event_log events = {0};
    purr_world_tick_events(&world, NULL, &events);
    purr_local_events(&local, &events);
    purr_event_log_free(&events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

PURR_TEST(data_states_change_as_the_classes_say)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    purr_entity guard = find(&world);
    for (int i = 0; i < 4 && purr_entity_is_null(guard); i++) {
        tick();
        guard = find(&world);
    }
    PURR_REQUIRE(!purr_entity_is_null(guard));
    int kind = purr_get_Guard(&world, guard).current.kind, enters = kind == CHASE, leaves = 0;
    float elapsed = purr_get_Guard(&world, guard).current.elapsed;
    PURR_CHECK(kind == PATROL || kind == CHASE);
    for (int t = 0; t < 40 * CYCLES; t++) {
        tick();
        const Guard now = purr_get_Guard(&world, guard);
        if (kind == PATROL) {
            // It sees the player at each of its ticks: Exit, then a new Chase, entered and not yet run
            PURR_CHECK(now.current.kind == CHASE && now.current.elapsed == 0.0f && now.speed == 6.0f);
            enters++;
        } else if (elapsed + 1.0f / 30.0f > 1.0f) {
            PURR_CHECK(now.current.kind == PATROL && now.speed == 0.0f);
            leaves++;
        } else {
            PURR_CHECK(now.current.kind == CHASE && now.speed == 6.0f);
            PURR_CHECK(fabsf(now.current.elapsed - (elapsed + 1.0f / 30.0f)) < 1e-5f);
        }
        kind = now.current.kind;
        elapsed = now.current.elapsed;
    }
    printf("    entered Chase %d times, left it %d times\n", enters, leaves);
    PURR_CHECK(enters >= CYCLES && leaves >= CYCLES);
    // Each Enter played it 3 times over, each ring of the Bell's once, and all of them on the guard's object
    const int32_t heard = (int32_t)purr_list_count(local.ShownHeard.on);
    int alarms = 0, rings = 0;
    for (int32_t i = 0; i < heard; i++) {
        const purr_entity *on = purr_list_at(local.ShownHeard.on, i, sizeof(purr_entity));
        const int32_t *times = purr_list_at(local.ShownHeard.times, i, sizeof(int32_t));
        PURR_REQUIRE(on != NULL && times != NULL);
        PURR_CHECK(purr_has_Guard(&world, *on) && !purr_has_Bell(&world, *on));
        alarms += *times == 3;
        rings += *times == 1;
    }
    printf("    alarms %d, rings %d\n", alarms, rings);
    PURR_CHECK(alarms == enters && rings >= 40 * CYCLES && alarms + rings == heard);
    purr_local_free(&local);
    purr_world_free(&world);
}

static purr_entity find_miner(purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Miner(w, e)) return e;
    }
    return (purr_entity){0};
}

// What the states share is the base's: `base.Tick(miner)` counts, and the state goes on with what it counted. By the
// C#: a dig adds 1, 2 and 3 to the ore, then a haul of 5 ticks says which it is at, and it starts over.
PURR_TEST(data_states_go_on_after_what_their_base_does)
{
    enum { DIG = 1, HAUL = 2, DIGS = 3, HAULS = 5 };
    purr_world_init(&world, 1.0f / 30.0f);
    purr_entity miner = find_miner(&world);
    for (int i = 0; i < 4 && purr_entity_is_null(miner); i++) {
        purr_world_tick(&world);
        miner = find_miner(&world);
    }
    PURR_REQUIRE(!purr_entity_is_null(miner));
    Miner was = purr_get_Miner(&world, miner);
    PURR_CHECK(was.state.kind == DIG);
    int kind = was.state.kind, at = was.state.ticks, ore = was.ore, hauled = was.hauled;
    PURR_CHECK(at == ore && at <= 1 && hauled == 0);
    for (int t = 0; t < 3 * (DIGS + HAULS); t++) {
        purr_world_tick(&world);
        at++;
        if (kind == DIG) ore += at;
        else hauled = at;
        if (at == (kind == DIG ? DIGS : HAULS)) {
            kind = kind == DIG ? HAUL : DIG;
            at = 0;
        }
        const Miner now = purr_get_Miner(&world, miner);
        PURR_CHECK(now.state.kind == kind && now.state.ticks == at && now.ore == ore && now.hauled == hauled);
    }
    PURR_CHECK(ore >= 3 * (1 + 2 + 3) && hauled == HAULS);
    purr_world_free(&world);
}

// The state is the match's: from a copy taken at any tick, as a rollback goes back to one, it goes on to the same hash
PURR_TEST(data_states_go_back_and_on_to_the_same_match)
{
    static purr_world copy;
    purr_world_init(&world, 1.0f / 30.0f);
    for (int at = 0; at < 40; at++) {
        purr_world_copy(&copy, &world);
        PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
        for (int i = 0; i < 8; i++) purr_world_tick(&world);
        const uint64_t hash = purr_world_hash(&world);
        // Back to the copy, and the same ticks again
        purr_world_copy(&world, &copy);
        for (int i = 0; i < 8; i++) purr_world_tick(&world);
        PURR_CHECK(purr_world_hash(&world) == hash);
        purr_world_copy(&world, &copy);
        purr_world_tick(&world);
        purr_world_free(&copy);
    }
    purr_world_free(&world);
}
