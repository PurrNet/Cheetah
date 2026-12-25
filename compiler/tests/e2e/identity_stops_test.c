// Unity's CancelInvoke, IsInvoking, StopAllCoroutines and StopCoroutine by a name, as the C# front end lowers them
// (compiler/csharp/tests/identity-stops, whose expected Purr this game is), run. Every number is worked out by hand
// from the C#.
//
// A tick is a tenth of a second. Each alarm counts its ticks in `age`, and in its first tick asks for `Ring` in half
// a second (it rings in the sixth tick) and for `Chime` in a tenth and then every fifth (ticks 2, 4, 6, ...), and
// starts by their names `Flash`, which counts every tick, and `Blink(2)`, which counts in ticks 1 and 3, waits from the fifth for
// `ready` (set in the ninth), then a tick, and stamps `done` with the tick it ended in, the tenth. Tasks go on after
// a tick's systems, so what an Update cancels or stops in a tick does not go on in that tick. Each alarm is told the
// tick to cancel or stop in. Last, a siren starts `Wail` by its call and never stops it, and a beacon starts `Pulse` by its call and twice by its name, and stops it by its name; a dawn's `IEnumerator Start()`
// is stopped by its name, and it starts coroutines by their names, with a value or without.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
static purr_entity ALARM[7], BELL[2], SIREN, BEACON, DAWN;

enum { PLAIN, RING_CANCELLED, ALL_CANCELLED, FLASH_STOPPED, BLINK_STOPPED, BLINK_STOPPED_LATE, ALL_STOPPED };

static void start(void)
{
    purr_world_init(&world, 0.1f);
    for (int i = 0; i < 7; i++) ALARM[i] = purr_entity_in_slot(&world.entities, (uint32_t)(1 + i));
    for (int i = 0; i < 2; i++) BELL[i] = purr_entity_in_slot(&world.entities, (uint32_t)(8 + i));
    SIREN = purr_entity_in_slot(&world.entities, 10);
    BEACON = purr_entity_in_slot(&world.entities, 11);
    DAWN = purr_entity_in_slot(&world.entities, 12);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Alarm alarm(int which)
{
    return purr_get_Alarm(&world, ALARM[which]);
}

// Nothing cancelled or stopped: the counts cost nothing of what runs
PURR_TEST(identity_stops_what_is_not_stopped_runs_as_it_did)
{
    start();
    for (int i = 0; i < 7; i++) PURR_REQUIRE(purr_has_Alarm(&world, ALARM[i]));
    ticks(3);
    PURR_CHECK(alarm(PLAIN).ringing == 1 && alarm(PLAIN).any == 1); // The ring waits, and so does the chime
    ticks(9);
    const Alarm a = alarm(PLAIN);
    PURR_CHECK(a.age == 12);
    PURR_CHECK(a.rings == 1 && a.ringAt == 6);
    PURR_CHECK(a.chimes == 6);                    // Ticks 2, 4, 6, 8, 10 and 12
    PURR_CHECK(a.flashes == 12);
    PURR_CHECK(a.blinks == 2 && a.done == 10);
    PURR_CHECK(a.ringing == 0 && a.any == 1);     // It rang; the chime still repeats
    PURR_CHECK(a.askedAgain == 0);                // In the fifth tick a ring was waiting: IsInvoking, and none asked
}

// CancelInvoke(nameof(Ring)) and CancelInvoke(): what was asked for before it is not called, what is asked after is
PURR_TEST(identity_stops_a_cancelled_call_is_not_made)
{
    start();
    ticks(3);
    PURR_CHECK(alarm(RING_CANCELLED).ringing == 0 && alarm(RING_CANCELLED).any == 1); // Cancelled in this tick
    ticks(9);
    const Alarm b = alarm(RING_CANCELLED);
    PURR_CHECK(b.askedAgain == 1);                // None waited in the fifth tick, so it asked again
    PURR_CHECK(b.rings == 1 && b.ringAt == 7);    // ...and that one rang, two ticks on; the first, due in the sixth, never
    PURR_CHECK(b.chimes == 6 && b.ringing == 0 && b.any == 1);
    const Alarm c = alarm(ALL_CANCELLED);
    PURR_CHECK(c.rings == 0 && c.ringAt == 0);
    PURR_CHECK(c.chimes == 1);                    // The second tick's; the fourth's was cancelled by that tick's Update
    PURR_CHECK(c.ringing == 0 && c.any == 0);
    PURR_CHECK(c.flashes == 12 && c.done == 10);  // A coroutine is no later call
}

// StopCoroutine by a name: every one of that name ends where it next goes on, and no other
PURR_TEST(identity_stops_a_coroutine_stopped_by_its_name_ends_at_its_next_wait)
{
    start();
    ticks(12);
    const Alarm d = alarm(FLASH_STOPPED);
    PURR_CHECK(d.flashes == 2);                   // Ticks 1 and 2; stopped in the third
    PURR_CHECK(d.blinks == 2 && d.done == 10);
    const Alarm e = alarm(BLINK_STOPPED);
    PURR_CHECK(e.blinks == 2 && e.done == 0);     // Stopped in the fourth tick, in its wait of seconds
    PURR_CHECK(e.flashes == 12);
    const Alarm f = alarm(BLINK_STOPPED_LATE);
    PURR_CHECK(f.blinks == 2 && f.done == 0);     // Stopped in the seventh, while it waits for `ready`
    PURR_CHECK(f.flashes == 12);
    PURR_CHECK(f.rings == 1 && f.chimes == 6);    // A later call is no coroutine
}

// StopAllCoroutines: every coroutine the class has running
PURR_TEST(identity_stops_stop_all_ends_every_coroutine)
{
    start();
    ticks(12);
    const Alarm g = alarm(ALL_STOPPED);
    PURR_CHECK(g.flashes == 1 && g.blinks == 1 && g.done == 0); // Each ran its first tick, and was stopped in the second
    PURR_CHECK(g.rings == 1 && g.ringAt == 6 && g.chimes == 6);
}

// A class that cancels and never asks IsInvoking, whose method reads nothing of the class
PURR_TEST(identity_stops_a_class_that_only_cancels_keeps_one_count)
{
    start();
    PURR_REQUIRE(purr_has_Bell(&world, BELL[0]) && purr_has_Bell(&world, BELL[1]));
    ticks(6);
    PURR_CHECK(purr_get_Transform(&world, BELL[0]).localPosition.y == 1.0f); // Ding, in the third tick
    PURR_CHECK(purr_get_Transform(&world, BELL[1]).localPosition.y == 0.0f); // Cancelled in the second
}

// A `Wail` started as `StartCoroutine(Wail())` and never stopped (a stop by its name would end nothing, in Unity as
// here, and is refused): the siren wails once in its start and once a tick after, on and on.
PURR_TEST(identity_stops_a_coroutine_started_by_its_call_goes_on)
{
    start();
    PURR_REQUIRE(purr_has_Siren(&world, SIREN));
    ticks(2);
    PURR_CHECK(purr_get_Siren(&world, SIREN).wails == 2);
    ticks(6);
    const Siren s = purr_get_Siren(&world, SIREN);
    PURR_CHECK(s.age == 8 && s.wails == 8);
}

// `Pulse` started by its call and twice by its name in the first tick, each counting once in its start and once a
// tick after, and `StopCoroutine(nameof(Pulse))` in the third: Unity's ends the two started by the name (all of them,
// however many) and leaves the one started by its call, so from the third tick one pulse a tick is counted.
PURR_TEST(identity_stops_a_stop_by_a_name_ends_only_those_started_by_it)
{
    start();
    PURR_REQUIRE(purr_has_Beacon(&world, BEACON));
    ticks(1);
    PURR_CHECK(purr_get_Beacon(&world, BEACON).pulses == 3);
    ticks(1);
    PURR_CHECK(purr_get_Beacon(&world, BEACON).pulses == 6);
    ticks(1);
    PURR_CHECK(purr_get_Beacon(&world, BEACON).pulses == 7); // Stopped before the tick's step: the call's goes on
    ticks(3);
    PURR_CHECK(purr_get_Beacon(&world, BEACON).pulses == 10);
}

// Each as Unity's own run has it (UnityStopsTests). The dawn's `IEnumerator Start()`, which Unity starts by its name,
// counts a rise a tick until `StopCoroutine("Start")` in the third tick ends it there, before its step. In its first
// tick it starts `Brighten` by its name with `2`, which Unity hands to its `float` as `2f`: 2 more glow in the start and
// each tick after; `Dim` with `0.5`, a `double`, which Unity hands to its `float` as `0.5f`; `Step` with `-2.7f`,
// which Unity hands to its `int` as -2, toward zero; and `Chime`, which takes nothing, by its name alone: a chime a
// tick.
PURR_TEST(identity_stops_a_start_is_stopped_by_its_name_and_a_value_is_handed_as_unity_hands_it)
{
    start();
    PURR_REQUIRE(purr_has_Dawn(&world, DAWN));
    ticks(2);
    const Dawn two = purr_get_Dawn(&world, DAWN);
    PURR_CHECK(two.rises > 0);
    PURR_CHECK(two.glow == 4.0f && two.dim == 1.0f && two.steps == -4 && two.chimes == 2);
    ticks(6);
    const Dawn eight = purr_get_Dawn(&world, DAWN);
    PURR_CHECK(eight.age == 8 && eight.rises == two.rises);
    PURR_CHECK(eight.glow == 16.0f && eight.dim == 4.0f && eight.steps == -16 && eight.chimes == 8);
}
