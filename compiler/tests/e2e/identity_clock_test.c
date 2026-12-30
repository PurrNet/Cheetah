// Unity's clock as the C# front end lowers it (compiler/csharp/tests/identity-clock, whose expected Purr this game
// is), run: when a coroutine goes on after each kind of wait, when a method called later is called, and when what is
// destroyed later goes. A tick is a tenth of a second, and each class's Update counts its ticks in `age`, which the
// code stamps where it goes on: a stamp is the tick it ran in. Tasks go on after a tick's systems, as Unity's
// coroutines go on after its Updates.
#include <stddef.h>
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns.
static purr_entity SMOKE, FUSE, BEEPER, SHELL, SPARK;

static void start(void)
{
    purr_world_init(&world, 0.1f);
    SMOKE = purr_entity_in_slot(&world.entities, 1);
    FUSE = purr_entity_in_slot(&world.entities, 2);
    BEEPER = purr_entity_in_slot(&world.entities, 3);
    SHELL = purr_entity_in_slot(&world.entities, 4);
    SPARK = purr_entity_in_slot(&world.entities, 5);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

// `[On<Events.Spawned>] IEnumerator Start()`: every wait a `yield` says, each as long as Unity's.
PURR_TEST(identity_clock_a_coroutine_waits_as_each_yield_says)
{
    start();
    PURR_REQUIRE(purr_has_Fuse(&world, FUSE));
    // It began as the entity was made, before the first tick, and ran until its first wait
    PURR_CHECK(purr_get_Fuse(&world, FUSE).began == 1);
    ticks(40);
    const Fuse fuse = purr_get_Fuse(&world, FUSE);
    // new WaitForSeconds(0.5f), from before the first tick: five ticks pass, and it goes on with the sixth, as a
    // coroutine Unity started in Start goes on after the Update of the frame its time has come in
    PURR_CHECK(fuse.afterConstant == 6);
    PURR_CHECK(fuse.afterField == 9);  // new WaitForSeconds(wait), 0.3: three ticks
    PURR_CHECK(fuse.afterNone == 10);  // new WaitForSeconds(none), 0: a tick, where Purr's own wait of nothing waits none
    PURR_CHECK(fuse.afterWorked == 12); // new WaitForSeconds(Length()), 0.2
    PURR_CHECK(fuse.worked == 1);       // ...worked out once
    PURR_CHECK(fuse.afterNull == 13);   // yield return null
    PURR_CHECK(fuse.afterFixed == 14);  // new WaitForFixedUpdate()
    PURR_CHECK(fuse.afterUntil == 20);  // new WaitUntil(() => ready): in the tick whose Update set it
    PURR_CHECK(fuse.afterTrue == 21);   // ...and one that is true already goes on a tick later, as Unity's does a frame later
    PURR_CHECK(fuse.afterWhile == 23);  // new WaitWhile(() => age < 23)
    PURR_CHECK(fuse.afterInner == 25);  // yield return Pause(2): the other coroutine to its end
    PURR_CHECK(fuse.ended == 0);        // yield break
}

// A handler of the game's own event that waits, sent in the second tick.
PURR_TEST(identity_clock_a_handler_of_an_event_waits)
{
    start();
    ticks(5);
    Fuse fuse = purr_get_Fuse(&world, FUSE);
    PURR_CHECK(fuse.litAt == 2 && fuse.burntAt == 0);
    ticks(1);
    fuse = purr_get_Fuse(&world, FUSE);
    PURR_CHECK(fuse.burntAt == 6); // Two ticks, then 0.2 seconds
    PURR_CHECK(fuse.coolAt == 0);
    ticks(1);
    PURR_CHECK(purr_get_Fuse(&world, FUSE).coolAt == 7); // new WaitForSeconds(0): a tick, as Unity waits a frame
}

// Invoke and InvokeRepeating, asked in the first tick.
PURR_TEST(identity_clock_invoke_calls_its_method_in_the_matchs_time)
{
    start();
    ticks(1);
    Beeper beeper = purr_get_Beeper(&world, BEEPER);
    PURR_CHECK(beeper.soonAt == 0 && beeper.bangAt == 0 && beeper.beeps == 0); // Nothing is called in the tick that asks
    ticks(1);
    beeper = purr_get_Beeper(&world, BEEPER);
    PURR_CHECK(beeper.soonAt == 2); // Invoke("Soon", 0): the next tick
    ticks(12);
    beeper = purr_get_Beeper(&world, BEEPER);
    PURR_CHECK(beeper.bangAt == 4); // Invoke(nameof(Bang), 0.3f)
    // InvokeRepeating(nameof(Beep), 0.2f, 0.5f): after two ticks, then every five
    PURR_CHECK(beeper.firstBeepAt == 3);
    PURR_CHECK(beeper.beeps == 3 && beeper.lastBeepAt == 13);
    PURR_CHECK(world.Tally.beeps == 3);
}

// What an entity asked to be called later ends with it: Unity cancels a destroyed object's invokes too.
PURR_TEST(identity_clock_what_an_entity_waits_for_ends_with_it)
{
    start();
    ticks(14);
    PURR_CHECK(purr_entity_alive(&world.entities, BEEPER));
    ticks(1); // Its fifteenth Update destroys it
    PURR_CHECK(!purr_entity_alive(&world.entities, BEEPER));
    ticks(25);
    PURR_CHECK(world.Tally.beeps == 3); // The beep of tick 18 never came
}

// Destroy(gameObject, seconds): in the match's time, by a task that is the world's.
PURR_TEST(identity_clock_destroy_later_outlives_who_asked)
{
    start();
    ticks(3);
    PURR_CHECK(purr_entity_alive(&world.entities, SHELL) && purr_entity_alive(&world.entities, SMOKE));
    ticks(1); // Asked in tick 2 with 0.2 seconds
    PURR_CHECK(!purr_entity_alive(&world.entities, SHELL));
    PURR_CHECK(purr_entity_alive(&world.entities, SMOKE));
    ticks(2);
    PURR_CHECK(purr_entity_alive(&world.entities, SMOKE) && world.Tally.smokeGoneAt == 0);
    ticks(1); // ...and the smoke with 0.5, though the shell that asked is gone
    PURR_CHECK(!purr_entity_alive(&world.entities, SMOKE));
    PURR_CHECK(world.Tally.smokeGoneAt == 7);
    // Asked again with 0.9: in tick 11 there is none to destroy, and nothing else goes
    ticks(10);
    PURR_CHECK(purr_entity_alive(&world.entities, FUSE));
    PURR_CHECK(world.Tally.smokeGoneAt == 7);
}

// Destroy(gameObject, 0): no time at all is the end of the tick that asks, as Destroy(gameObject) is.
PURR_TEST(identity_clock_destroy_later_by_nothing_is_this_tick)
{
    start();
    ticks(2);
    PURR_CHECK(purr_entity_alive(&world.entities, SPARK));
    ticks(1); // Its third Update asks
    PURR_CHECK(!purr_entity_alive(&world.entities, SPARK));
}

// What waits is the match's: a copy of the world taken while coroutines, invokes and a delayed destroy wait goes on
// as the world does, and so does one packed to bytes and read back (what a player who joins is sent).
PURR_TEST(identity_clock_waiting_tasks_are_in_a_snapshot)
{
    start();
    ticks(3);
    static purr_world copy, packed;
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&packed, bytes, size));
    free(bytes);
    for (int i = 0; i < 30; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
        purr_world_tick(&packed);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&copy));
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&packed));
    }
    PURR_CHECK(purr_get_Fuse(&copy, FUSE).afterInner == 25 && purr_get_Fuse(&packed, FUSE).afterInner == 25);
    PURR_CHECK(copy.Tally.beeps == 3 && packed.Tally.beeps == 3);
    PURR_CHECK(packed.Tally.smokeGoneAt == 7);
    purr_world_free(&copy);
    purr_world_free(&packed);
}
