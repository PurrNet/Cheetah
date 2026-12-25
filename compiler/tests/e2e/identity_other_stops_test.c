// Stops on another object, and stops of coroutines that wait for one another, as the C# front end lowers them
// (compiler/csharp/tests/identity-other-stops, whose expected Purr this game is), run. Every number is worked out by
// hand from the C#.
//
// A tick is a tenth of a second and each object counts its ticks in `age`. Systems run Nest, Striker, Target in each
// tick, and tasks go on after them, as Unity's coroutines go on after its Updates. Each target in its first tick asks
// for `Ring` in half a second (tick 6) and `Chime` in a tenth and every fifth after (ticks 2, 4, 6, 8), and starts
// `Flash` by its name, which counts once in the call and once a tick after; its [On<T>] `Start` counts once a tick. Its striker
// pokes it in tick 1, which starts the target's `Ping` (counted on the striker, once a tick from tick 2), and in tick
// 3 stops or cancels what its mode says, on the target: by the target's tasks (`Task.CancelAll`), and a cancel by
// the target's counts. The seventh target stops all of its own in tick 3, by its counts.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
static purr_entity TARGET[7], STRIKER[7], NEST[6];

enum { PLAIN, FLASH_STOPPED, ALL_STOPPED, RING_CANCELLED, ALL_CANCELLED, PING_ASKED, OWN_STOPPED };

static void start(void)
{
    purr_world_init(&world, 0.1f);
    for (int i = 0; i < 7; i++) TARGET[i] = purr_entity_in_slot(&world.entities, (uint32_t)(1 + i));
    for (int i = 0; i < 7; i++) STRIKER[i] = purr_entity_in_slot(&world.entities, (uint32_t)(8 + i));
    for (int i = 0; i < 6; i++) NEST[i] = purr_entity_in_slot(&world.entities, (uint32_t)(15 + i));
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Target target(int which)
{
    return purr_get_Target(&world, TARGET[which]);
}

static Striker striker(int which)
{
    return purr_get_Striker(&world, STRIKER[which]);
}

static Nest nest(int which)
{
    return purr_get_Nest(&world, NEST[which]);
}

// `target.StopCoroutine("Flash")` and `target.StopAllCoroutines()` in tick 3 end the target's tasks before the tick's
// step: `Flash` counted in ticks 1 and 2, and `Ping` in tick 2. The fifth striker asks nothing (a stop by `Ping`'s
// name, which it was started by its call and no stop by its name finds, is refused). The rest go on.
PURR_TEST(identity_other_stops_another_objects_coroutines_end_at_the_stop)
{
    start();
    for (int i = 0; i < 7; i++) PURR_REQUIRE(purr_has_Target(&world, TARGET[i]) && purr_has_Striker(&world, STRIKER[i]));
    ticks(2);
    for (int i = 0; i < 7; i++) PURR_CHECK(target(i).flashes == 2 && striker(i).pings == 1);
    ticks(6);
    PURR_CHECK(target(PLAIN).flashes == 8 && striker(PLAIN).pings == 7);
    PURR_CHECK(target(FLASH_STOPPED).flashes == 2 && striker(FLASH_STOPPED).pings == 7);
    PURR_CHECK(target(ALL_STOPPED).flashes == 2 && striker(ALL_STOPPED).pings == 1);
    PURR_CHECK(target(PING_ASKED).flashes == 8 && striker(PING_ASKED).pings == 7);
    // The seventh's own StopAllCoroutines, by its counts: the same lines run
    PURR_CHECK(target(OWN_STOPPED).flashes == 2 && striker(OWN_STOPPED).pings == 1);
}

// Unity's `IEnumerator Start()`, an [On<T>] coroutine, is stopped with the rest: by another object's
// `StopAllCoroutines()` (its task) and by the object's own (its count). The others count on.
PURR_TEST(identity_other_stops_a_heard_coroutine_is_stopped_with_the_rest)
{
    start();
    ticks(2);
    int at[7];
    for (int i = 0; i < 7; i++) at[i] = target(i).started;
    ticks(6);
    for (int i = 0; i < 7; i++)
    {
        bool stopped = i == ALL_STOPPED || i == OWN_STOPPED;
        PURR_CHECK(target(i).started == at[i] + (stopped ? 0 : 6));
    }
}

// A stop of coroutines cancels no later call (Unity's too): `Ring` in tick 6 and `Chime` in ticks 2 to 8. The
// striker's `target.CancelInvoke("Ring")` cancels the ring alone, and `target.IsInvoking` reads the target's own
// counts before and after; `target.CancelInvoke()` cancels the chimes after tick 2 as well.
PURR_TEST(identity_other_stops_another_objects_later_calls_are_cancelled)
{
    start();
    ticks(3);
    PURR_CHECK(striker(RING_CANCELLED).before && !striker(RING_CANCELLED).after && striker(RING_CANCELLED).any);
    PURR_CHECK(!striker(PLAIN).before && !striker(PLAIN).any); // Asked of nothing
    ticks(2);
    for (int i = 0; i < 7; i++) PURR_CHECK(target(i).rings == 0);
    ticks(1);
    for (int i = 0; i < 7; i++)
    {
        bool cancelled = i == RING_CANCELLED || i == ALL_CANCELLED;
        PURR_CHECK(target(i).rings == (cancelled ? 0 : 1));
    }
    ticks(2);
    for (int i = 0; i < 7; i++) PURR_CHECK(target(i).chimes == (i == ALL_CANCELLED ? 1 : 4));
}

// Each nest starts by their names `Outer`, which waits for `Inner` in its frame, and `Holder`, which starts an `Inner`
// by its name and waits for it; each `Inner` waits 0.3 seconds (to tick 4). In tick 2 the nest stops what its mode
// says: `Outer` (it ends with the `Inner` in its frame), `Inner` by its name (only the one `Holder` started, which is a
// coroutine of its own, and `Holder` waits for ever, so goes no further), `Holder` (the `Inner` it started goes on), or
// all. Unity's own run has each of the five (UnityStopsTests). The sixth nest stops nothing itself: a robber stops its
// `Inner` by its name in tick 2, from outside, and it ends as the second's does.
PURR_TEST(identity_other_stops_coroutines_that_wait_for_another)
{
    start();
    for (int i = 0; i < 6; i++) PURR_REQUIRE(purr_has_Nest(&world, NEST[i]));
    ticks(3);
    for (int i = 0; i < 6; i++) PURR_CHECK(nest(i).innerRuns == 2 && nest(i).innerDone == 0);
    ticks(2);
    PURR_CHECK(nest(0).innerDone == 2 && nest(0).outerDone == 4 && nest(0).heldDone == 4);
    PURR_CHECK(nest(1).innerDone == 1 && nest(1).outerDone == 0 && nest(1).heldDone == 4);
    PURR_CHECK(nest(2).innerDone == 1 && nest(2).outerDone == 4 && nest(2).heldDone == 0);
    PURR_CHECK(nest(3).innerDone == 2 && nest(3).outerDone == 4 && nest(3).heldDone == 0);
    PURR_CHECK(nest(4).innerDone == 0 && nest(4).outerDone == 0 && nest(4).heldDone == 0);
    PURR_CHECK(nest(5).innerDone == 1 && nest(5).outerDone == 4 && nest(5).heldDone == 0);
    ticks(5);
    for (int i = 0; i < 6; i++) PURR_CHECK(nest(i).innerRuns == 2);
    PURR_CHECK(nest(5).heldDone == 0);
}
