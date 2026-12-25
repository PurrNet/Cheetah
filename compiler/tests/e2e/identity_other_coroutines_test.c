// Coroutines started on another object, as the C# front end lowers them (compiler/csharp/tests/identity-other-coroutines,
// whose expected Purr this game is), run: `target.StartCoroutine(target.Flash())`, `target.TakeDamage(3)` and
// `target.Hit()` (methods that start one, at two depths of calls), one started on an object destroyed in the same
// tick, one kept in the striker's field and stopped, and a method that starts one and returns a value. Each is the
// target's task, as Unity's is the target's coroutine: it runs on the target's fields, goes on when the striker that
// started it is destroyed, and ends with the target. And a coroutine of the sweeper's handed a target, which reaches it
// through the parameter. Every number is worked out by hand from the C#.
//
// A tick is a tenth of a second and each object counts its ticks in `age`. Tasks go on after a tick's systems, as
// Unity's coroutines go on after its Updates, so `flashedAt`, the target's age when a flash ends, is the tick it ended
// in. `Flash` counts `flashes` inside the call that starts it, waits 0.2 seconds (two ticks) and counts `flashed`.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
static purr_entity TARGET, SPARE, STRIKER, SWEEPER;

static void start(void)
{
    purr_world_init(&world, 0.1f);
    TARGET = purr_entity_in_slot(&world.entities, 1);
    SPARE = purr_entity_in_slot(&world.entities, 2);
    STRIKER = purr_entity_in_slot(&world.entities, 3);
    SWEEPER = purr_entity_in_slot(&world.entities, 4);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Target target(void)
{
    return purr_get_Target(&world, TARGET);
}

static Striker striker(void)
{
    return purr_get_Striker(&world, STRIKER);
}

// `target.TakeDamage(3)` in the striker's first tick: the target's hp, and its coroutine run to its first yield inside
// the call, as Unity runs it, so the striker's next line reads the flash counted
PURR_TEST(identity_other_coroutines_a_method_called_on_another_starts_its_coroutine)
{
    start();
    PURR_REQUIRE(purr_has_Target(&world, TARGET) && purr_has_Target(&world, SPARE) && purr_has_Striker(&world, STRIKER));
    ticks(1);
    PURR_CHECK(target().hp == 97 && target().flashes == 1 && target().flashed == 0);
    PURR_CHECK(striker().flashesSeen == 1);
    PURR_CHECK(purr_get_Target(&world, SPARE).flashes == 0); // The spare's fields are its own
    ticks(2); // 0.2 seconds: it ends in the third tick, on the target's age
    PURR_CHECK(target().flashed == 1 && target().flashedAt == 3);
}

// `target.StartCoroutine(target.Flash())`: the second, in tick 2, ends in tick 4; the third, started in tick 3 and kept in
// the striker's `routine`, is stopped by `target.StopCoroutine(routine)` in tick 4 and never ends
PURR_TEST(identity_other_coroutines_one_started_on_another_and_one_kept_and_stopped)
{
    start();
    ticks(2);
    PURR_CHECK(target().flashes == 2 && target().flashed == 0);
    ticks(1);
    PURR_CHECK(target().flashes == 3 && target().flashed == 1);
    ticks(1);
    PURR_CHECK(target().flashed == 2 && target().flashedAt == 4);
    ticks(1); // Tick 5 would end the third: it was stopped. `target.Hit()` starts the fourth
    PURR_CHECK(target().flashed == 2 && target().flashes == 4 && target().hp == 96);
    ticks(2);
    PURR_CHECK(target().flashed == 3 && target().flashedAt == 7);
}

// `spare.StartCoroutine(spare.Watch())` in tick 2, and the spare destroyed in the same tick: the coroutine ends with the
// spare and never writes the striker's `seen`. The target's, started in tick 6, waits a tick and writes the target's hp.
PURR_TEST(identity_other_coroutines_one_ends_with_the_object_it_runs_on)
{
    start();
    ticks(3);
    PURR_CHECK(!purr_has_Target(&world, SPARE));
    PURR_CHECK(striker().seen == 0);
    ticks(3);
    PURR_CHECK(striker().seen == 0);
    ticks(1);
    PURR_CHECK(striker().seen == 96);
}

// The striker destroys itself in tick 8: the flash it started in tick 7 goes on, as the target's, and ends in tick 9
PURR_TEST(identity_other_coroutines_one_goes_on_without_the_object_that_started_it)
{
    start();
    ticks(8);
    PURR_CHECK(!purr_has_Striker(&world, STRIKER));
    PURR_CHECK(target().flashes == 5 && target().flashed == 3);
    ticks(1);
    PURR_CHECK(target().flashed == 4 && target().flashedAt == 9);
}

// The sweeper's `found.Hit()` on each target it finds in tick 9 (the spare is gone), and the target's own `Bleed()` in
// tick 10, a method that starts one and returns the hp. The sweeper's own `Drain(found)`, handed the target, takes 10
// of its hp after its wait, in tick 10's tasks: after the target's Update read it.
PURR_TEST(identity_other_coroutines_found_and_returning_a_value)
{
    start();
    ticks(9);
    PURR_CHECK(purr_has_Sweeper(&world, SWEEPER));
    PURR_CHECK(target().hp == 95 && target().flashes == 6);
    PURR_CHECK(purr_get_Sweeper(&world, SWEEPER).drained == 0);
    ticks(1);
    PURR_CHECK(target().bled == 95 && target().flashes == 7);
    PURR_CHECK(target().hp == 85 && purr_get_Sweeper(&world, SWEEPER).drained == 85);
    ticks(1);
    PURR_CHECK(target().flashed == 5 && target().flashedAt == 11);
    ticks(1);
    PURR_CHECK(target().flashed == 6 && target().flashedAt == 12);
}

// The fighter's coroutines take its Transform beside its fields, and are started by the trap: `fighter.Hurt(120)` in
// tick 1, whose Respawn counts the fall and sinks it by one inside the call and puts both back 0.2 seconds later, and
// `fighter.StartCoroutine(fighter.Respawn())` in tick 4. Two that only read the place start in tick 7, one through a
// method, and `Hurt(200)` in tick 8, in which the trap destroys itself: that Respawn goes on, as the fighter's
PURR_TEST(identity_other_coroutines_one_that_takes_the_transform_too)
{
    start();
    const purr_entity fighter = purr_entity_in_slot(&world.entities, 5), trap = purr_entity_in_slot(&world.entities, 6);
    PURR_REQUIRE(purr_has_Fighter(&world, fighter) && purr_has_Trap(&world, trap));
    ticks(1);
    PURR_CHECK(purr_get_Fighter(&world, fighter).hp == -20 && purr_get_Fighter(&world, fighter).falls == 1);
    PURR_CHECK(purr_get_Transform(&world, fighter).localPosition.y == -1.0f && purr_get_Trap(&world, trap).fallsSeen == 1);
    ticks(2);
    PURR_CHECK(purr_get_Fighter(&world, fighter).hp == 100 && purr_get_Transform(&world, fighter).localPosition.y == 5.0f);
    ticks(1);
    PURR_CHECK(purr_get_Fighter(&world, fighter).falls == 2 && purr_get_Transform(&world, fighter).localPosition.y == 4.0f);
    ticks(2);
    PURR_CHECK(purr_get_Transform(&world, fighter).localPosition.y == 5.0f && purr_get_Fighter(&world, fighter).seenAt == 0.0f);
    ticks(2);
    PURR_CHECK(!purr_has_Trap(&world, trap));
    PURR_CHECK(purr_get_Fighter(&world, fighter).hp == -100 && purr_get_Fighter(&world, fighter).falls == 3);
    PURR_CHECK(purr_get_Transform(&world, fighter).localPosition.y == 4.0f && purr_get_Fighter(&world, fighter).seenAt == 4.0f);
    ticks(2);
    PURR_CHECK(purr_get_Fighter(&world, fighter).hp == 100 && purr_get_Transform(&world, fighter).localPosition.y == 5.0f);
}
