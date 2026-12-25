// A state machine written in C# (compiler/csharp/tests/state-machines, whose lowered Purr this is), run: a guard
// patrols, chases what it sees (entering with a shout, leaving calm), attacks after 30 ticks of chasing, is made to
// attack again by an event, and patrols when it loses sight. Every count below is worked out by hand from the C#.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity guard(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Guard(&world, e)) return e;
    }
    return (purr_entity){0};
}

static Guard g(void) { return purr_get_Guard(&world, guard()); }

// The host sets one of the guard's fields between ticks
#define SET(field, value)                                                                                              \
    do {                                                                                                               \
        Guard set_ = g();                                                                                              \
        set_.field = (value);                                                                                          \
        purr_set_Guard(&world, guard(), set_);                                                                         \
    } while (0)

static void tick(void) { purr_world_tick(&world); }

// Ticks until the guard has run its machine once (the first tick makes it)
static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4 && (!purr_has_Guard(&world, guard()) || g().Steps == 0); i++) tick();
}

PURR_TEST(state_machines_run_enters_the_first_state_and_simulates_it)
{
    start();
    PURR_CHECK(g().Steps == 1); // Patrol has no enter: its simulate ran at the first run
    PURR_CHECK(g().purrMachine_Machine.entered == 0);
    tick();
    PURR_CHECK(g().Steps == 2 && g().Shouts == 0);
    purr_world_free(&world);
}

PURR_TEST(state_machines_a_state_set_is_left_and_entered_at_the_next_run)
{
    start();
    SET(SeesTarget, true);
    SET(Speed, 60.0f);
    tick(); // Patrol sees the target: state = Chase, nothing entered yet
    PURR_CHECK(g().Steps == 2 && g().state == State_Chase && g().Shouts == 0);
    tick(); // Patrol had no exit; Chase's enter shouts, then its simulate moves
    PURR_CHECK(g().Shouts == 1 && g().purrMachine_Machine.entered == 1 && g().Steps == 2);
    for (int i = 0; i < 30; i++) tick(); // TicksIn 1 .. 30: at 30 it sets Attack
    PURR_CHECK(g().state == State_Attack && g().Readies == 0 && g().Speed == 60.0f);
    tick(); // Chase's exit calms (Speed 0), Attack's enter readies, its simulate swings
    PURR_CHECK(g().Speed == 0.0f && g().Readies == 1 && g().Swings == 1 && g().Shouts == 1);
    purr_world_free(&world);
}

PURR_TEST(state_machines_restart_from_an_event_enters_the_state_again)
{
    start();
    SET(SeesTarget, true);
    SET(state, State_Attack); // set from outside the machine: entered at the next run
    tick();
    PURR_CHECK(g().Readies == 1 && g().Swings == 1);
    SET(Hit, true);
    tick(); // the swing sends Alarm; Hear restarts the machine
    PURR_CHECK(g().Swings == 2);
    for (int i = 0; i < 3 && g().Readies == 1; i++) tick();
    PURR_CHECK(g().Readies == 2 && g().state == State_Attack); // Attack entered again, though unchanged
    const int32_t swings = g().Swings;
    tick();
    PURR_CHECK(g().Readies == 2 && g().Swings == swings + 1); // and only once
    SET(SeesTarget, false);
    tick(); // the swing sees nothing: Patrol
    tick(); // Attack has no exit; Patrol's simulate steps
    PURR_CHECK(g().purrMachine_Machine.entered == 0 && g().Steps == 2);
    purr_world_free(&world);
}

static purr_entity door(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Door(&world, e)) return e;
    }
    return (purr_entity){0};
}

static Door d(void) { return purr_get_Door(&world, door()); }

#define SET_DOOR(field, value)                                                                                         \
    do {                                                                                                               \
        Door set_ = d();                                                                                               \
        set_.field = (value);                                                                                          \
        purr_set_Door(&world, door(), set_);                                                                           \
    } while (0)

// Two machines on one class, neither with an exit: the lock's runs first and lets the door's run
PURR_TEST(state_machines_two_machines_on_one_class_keep_their_own_state)
{
    start();
    tick();
    PURR_CHECK(d().Freed == 0 && d().purrMachine_Lock.entered == 0 && d().purrMachine_Swing.entered == -1);
    SET_DOOR(lockState, LockState_Free);
    tick(); // the lock frees; the door's machine runs for the first time and enters Shut
    PURR_CHECK(d().Freed == 1 && d().purrMachine_Swing.entered == 0 && d().Opened == 0);
    SET_DOOR(door, DoorState_Open);
    tick();
    PURR_CHECK(d().Opened == 1 && d().Waited == 1);
    for (int i = 0; i < 10; i++) tick(); // TicksIn 1 .. 10: at 10 the door shuts itself
    PURR_CHECK(d().Waited == 11 && d().door == DoorState_Shut);
    tick();
    PURR_CHECK(d().purrMachine_Swing.entered == 0 && d().Waited == 11 && d().Freed == 1);
    purr_world_free(&world);
}

PURR_TEST(state_machines_a_state_with_only_an_enter_runs_nothing_after)
{
    start();
    SET(Speed, 5.0f);
    SET(state, State_Stunned);
    tick();
    PURR_CHECK(g().Speed == 0.0f && g().purrMachine_Machine.entered == 3);
    SET(Speed, 5.0f);
    tick();
    tick();
    PURR_CHECK(g().Speed == 5.0f && g().Steps == 1); // entered once; nothing each tick
    purr_world_free(&world);
}
