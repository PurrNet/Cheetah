// Objects turned off and on by the simulation, as the C# front end lowers them (compiler/csharp/tests/identity-active,
// whose expected Purr this game is): what a Unity developer's `SetActive`, `activeSelf` and `activeInHierarchy` do,
// run, tick by tick, and through a copy and a packed world as a snapshot and a rollback have them.
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles as the Setup's spawns are recorded: the Blinker, the Lamp, the Partner, the Counter, the Sleeper.
static purr_entity BLINKER, LAMP, PARTNER, COUNTER;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    BLINKER = purr_entity_in_slot(&world.entities, 1);
    LAMP = purr_entity_in_slot(&world.entities, 2);
    PARTNER = purr_entity_in_slot(&world.entities, 3);
    COUNTER = purr_entity_in_slot(&world.entities, 4);
}

static void ticks(purr_world *w, int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

static int off(purr_world *w, purr_entity e) { return purr_has_UnityEngine_Inactive(w, e); }
static int self_off(purr_world *w, purr_entity e) { return purr_has_UnityEngine_InactiveSelf(w, e); }

// The Blinker turns itself off in its third tick: off from the end of that tick, its Update and LateUpdate not run while
// it is off, and on again from the end of the sixth, when its partner turns it on; every field kept as it was.
PURR_TEST(identity_active_update_stops_while_off_and_goes_on_after)
{
    start();
    PURR_CHECK(!off(&world, BLINKER) && !self_off(&world, BLINKER));
    ticks(&world, 3);
    Blinker blinker = purr_get_Blinker(&world, BLINKER);
    PURR_CHECK(blinker.ticks == 3 && blinker.seenOn == 3);
    PURR_CHECK(blinker.lates == 3); // Its LateUpdate in the tick it turned itself off in too: off from the tick's end
    PURR_CHECK(off(&world, BLINKER) && self_off(&world, BLINKER));
    ticks(&world, 3);
    blinker = purr_get_Blinker(&world, BLINKER);
    PURR_CHECK(blinker.ticks == 3 && blinker.seenOn == 3 && blinker.lates == 3); // No Update or LateUpdate in ticks 4 to 6
    PURR_CHECK(!off(&world, BLINKER) && !self_off(&world, BLINKER));
    ticks(&world, 1);
    blinker = purr_get_Blinker(&world, BLINKER);
    PURR_CHECK(blinker.ticks == 4 && blinker.seenOn == 4 && blinker.lates == 4); // ...and on again in the seventh, from where it was
}

// Another object reads `activeSelf` through a reference, as the World has it (the Blinker's own `SetActive` in tick 3
// is seen from tick 4), and calls a method of the object while it is off, which runs.
PURR_TEST(identity_active_a_reference_reads_it_and_calls_it_while_off)
{
    start();
    ticks(&world, 3);
    Partner partner = purr_get_Partner(&world, PARTNER);
    PURR_CHECK(partner.age == 3 && partner.offSeen == 0);
    ticks(&world, 3);
    partner = purr_get_Partner(&world, PARTNER);
    PURR_CHECK(partner.offSeen == 3);
    PURR_CHECK(purr_get_Blinker(&world, BLINKER).bumps == 3);
    ticks(&world, 1);
    PURR_CHECK(purr_get_Partner(&world, PARTNER).offSeen == 3);
}

// A GameObject field turned off and on by a value the code works out: off in the even ticks, on in the odd, and its
// own [Simulate] method run only in those.
PURR_TEST(identity_active_a_field_turned_off_by_a_value)
{
    start();
    ticks(&world, 1);
    PURR_CHECK(off(&world, LAMP)); // `SetActive(1 % 2 == 0)`
    ticks(&world, 1);
    PURR_CHECK(!off(&world, LAMP));
    ticks(&world, 5);
    PURR_CHECK(purr_get_Lamp(&world, LAMP).lit == 4);           // ticks 1, 3, 5 and 7
    PURR_CHECK(purr_get_Partner(&world, PARTNER).lampOff == 3); // seen off in ticks 2, 4 and 6
    PURR_CHECK(off(&world, LAMP));
}

// Unity's searches leave the object that is off out, and the ones told to include it find it.
PURR_TEST(identity_active_searches_leave_out_what_is_off)
{
    start();
    ticks(&world, 1);
    Counter counter = purr_get_Counter(&world, COUNTER);
    PURR_CHECK(counter.on == 1 && counter.every == 1 && counter.looped == 1 && counter.included == 1 && counter.first == 1);
    ticks(&world, 3);
    counter = purr_get_Counter(&world, COUNTER);
    PURR_CHECK(counter.on == 0 && counter.looped == 0 && counter.first == 0);
    PURR_CHECK(counter.every == 1 && counter.included == 1);
    ticks(&world, 3);
    counter = purr_get_Counter(&world, COUNTER);
    PURR_CHECK(counter.on == 1 && counter.looped == 1 && counter.first == 1);
}

// What is off is the match's: a copy and a packed world taken while the Blinker is off go on as the world does, to the
// same hash.
PURR_TEST(identity_active_off_is_in_a_snapshot_and_the_hash)
{
    static purr_world copy, decoded;
    start();
    ticks(&world, 4);
    PURR_REQUIRE(off(&world, BLINKER));
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&copy) == hash && purr_world_hash(&decoded) == hash);
    PURR_CHECK(off(&copy, BLINKER) && self_off(&copy, BLINKER) && off(&decoded, BLINKER) && self_off(&decoded, BLINKER));
    ticks(&world, 3);
    ticks(&copy, 3);
    ticks(&decoded, 3);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&decoded) == purr_world_hash(&world));
    PURR_CHECK(purr_get_Blinker(&copy, BLINKER).ticks == 4 && purr_get_Blinker(&decoded, BLINKER).ticks == 4);
    purr_world_free(&decoded);
    purr_world_free(&copy);
}
