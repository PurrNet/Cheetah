// Unity's messages of objects the simulation turns off and on, as the C# front end lowers them
// (compiler/csharp/tests/identity-active-messages, whose expected Purr this game is, with the two objects saved off the
// bake would add, e2e/identity_active_messages_baked.purr): `OnDisable` and `OnEnable` once a turn that changes
// something, in Unity's order; an object saved off woken as it is first on, and none of its messages sent where it
// never was; its coroutine stopped as it is turned off, and its later calls kept.
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The Lit with each mark: 1 to 3 made by the Setup, 4 and 5 saved off. Found by their marks, as the two handlers of
// the scene's EarlySpawned make them.
static purr_entity LIT[6];

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 6; i++) LIT[i] = (purr_entity){0};
    for (uint32_t slot = 1; slot < 16; slot++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, slot);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Lit(&world, e)) continue;
        const int mark = purr_get_Lit(&world, e).mark;
        if (mark >= 1 && mark <= 5) LIT[mark] = e;
    }
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Lit lit(int mark) { return purr_get_Lit(&world, LIT[mark]); }

// Made on: Awake, OnEnable and Start, in that order, as the match starts; saved off: none of them, and no Update.
PURR_TEST(identity_active_messages_made_on_and_saved_off)
{
    start();
    for (int mark = 1; mark <= 5; mark++) PURR_REQUIRE(purr_entity_alive(&world.entities, LIT[mark]));
    for (int mark = 1; mark <= 3; mark++) {
        const Lit l = lit(mark);
        PURR_CHECK(l.awakes == 1 && l.enables == 1 && l.starts == 1 && l.disables == 0);
        PURR_CHECK(l.awakeAt < l.enabledAt && l.enabledAt < l.startedAt);
        PURR_CHECK(l.burns == 1);
    }
    for (int mark = 4; mark <= 5; mark++) {
        const Lit l = lit(mark);
        PURR_CHECK(l.awakes == 0 && l.enables == 0 && l.starts == 0 && l.burns == 0);
        PURR_CHECK(purr_has_UnityEngine_Inactive(&world, LIT[mark]) && purr_has_UnityEngine_Unawoken(&world, LIT[mark]));
    }
    ticks(1);
    PURR_CHECK(lit(1).updates == 1 && lit(4).updates == 0);
}

// Turned off: OnDisable once, though it is turned off again the next tick; its coroutine stops there and doesn't start
// again as it is turned on, where its InvokeRepeating ticks on while it is off. Turned on: OnEnable once, though it is
// turned on again the next tick, and no Awake or Start, which it had; its Update again from the tick after.
PURR_TEST(identity_active_messages_off_and_on)
{
    start();
    ticks(3);
    Lit a = lit(1);
    PURR_CHECK(a.disables == 1 && a.enables == 1 && a.updates == 3);
    PURR_CHECK(world.Stamps.disables == 1);
    const int burnt = a.burns, ticked = a.ticks;
    ticks(1);
    a = lit(1);
    PURR_CHECK(a.disables == 1 && a.updates == 3 && a.burns == burnt);
    ticks(2);
    a = lit(1);
    PURR_CHECK(a.enables == 2 && a.awakes == 1 && a.starts == 1 && a.disables == 1);
    PURR_CHECK(a.updates == 3 && a.burns == burnt);
    PURR_CHECK(a.ticks > ticked); // Called while it was off, in ticks 4 to 6
    PURR_CHECK(a.disabledAt < a.enabledAt);
    ticks(1);
    a = lit(1);
    PURR_CHECK(a.enables == 2 && a.updates == 4 && a.burns == burnt);
}

// Off and on in one tick: OnDisable, then OnEnable, each once, and its Update not missed.
PURR_TEST(identity_active_messages_off_and_on_in_one_tick)
{
    start();
    ticks(7);
    Lit a = lit(1);
    PURR_CHECK(a.disables == 1 && a.enables == 2 && a.updates == 4);
    ticks(1);
    a = lit(1);
    PURR_CHECK(a.disables == 2 && a.enables == 3 && a.updates == 5);
    PURR_CHECK(a.disabledAt + 1 == a.enabledAt);
    PURR_CHECK(!purr_has_UnityEngine_Inactive(&world, LIT[1]));
    ticks(1);
    PURR_CHECK(lit(1).updates == 6);
}

// Turned by a value every tick: OnDisable as it first goes off, OnEnable as it first comes on, and nothing for the
// turns that change nothing.
PURR_TEST(identity_active_messages_by_a_value)
{
    start();
    ticks(11);
    Lit b = lit(2);
    PURR_CHECK(b.enables == 1 && b.disables == 0 && b.updates == 11);
    ticks(1);
    b = lit(2);
    PURR_CHECK(b.disables == 1 && b.updates == 12);
    ticks(3);
    b = lit(2);
    PURR_CHECK(b.disables == 1 && b.enables == 2 && b.updates == 12);
    ticks(1);
    PURR_CHECK(lit(2).updates == 13);
}

// Saved off and woken by a turn on: Awake, OnEnable and Start, in that order, then its Update; its coroutine runs.
PURR_TEST(identity_active_messages_woken_by_a_turn)
{
    start();
    ticks(4);
    PURR_CHECK(lit(4).awakes == 0);
    ticks(1);
    Lit d = lit(4);
    PURR_CHECK(d.awakes == 1 && d.enables == 1 && d.starts == 1 && d.disables == 0);
    PURR_CHECK(d.awakeAt < d.enabledAt && d.enabledAt < d.startedAt);
    PURR_CHECK(d.updates == 0 && d.burns == 1);
    PURR_CHECK(!purr_has_UnityEngine_Inactive(&world, LIT[4]) && !purr_has_UnityEngine_Unawoken(&world, LIT[4]));
    ticks(2);
    d = lit(4);
    PURR_CHECK(d.updates == 2 && d.burns == 3 && d.awakes == 1 && d.starts == 1);
}

// Destroyed: one never woken is sent neither OnDisable nor OnDestroy; one turned off first, OnDestroy and no second
// OnDisable.
PURR_TEST(identity_active_messages_destroyed_off)
{
    start();
    ticks(2);
    PURR_CHECK(!purr_entity_alive(&world.entities, LIT[5]));
    PURR_CHECK(world.Stamps.destroyed == 0 && world.Stamps.disables == 0);
    ticks(7);
    PURR_CHECK(lit(3).disables == 1);
    PURR_CHECK(world.Stamps.disables == 3); // The Lit 1's two, and this one's
    ticks(1);
    PURR_CHECK(!purr_entity_alive(&world.entities, LIT[3]));
    PURR_CHECK(world.Stamps.destroyed == 3 && world.Stamps.disables == 3);
    ticks(6);
    PURR_CHECK(world.Stamps.disables == 4); // ...and the Lit 2's, in tick 12
}

// What is off and never woken is the match's: a packed world taken while the Lit 1 is off and the Lit 4 never woken
// goes on as the world does, to the same hash, and wakes the Lit 4 as it does.
PURR_TEST(identity_active_messages_in_a_snapshot)
{
    static purr_world decoded;
    start();
    ticks(4);
    PURR_REQUIRE(purr_has_UnityEngine_Inactive(&world, LIT[1]) && purr_has_UnityEngine_Unawoken(&world, LIT[4]));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&decoded) == purr_world_hash(&world));
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&world);
        purr_world_tick(&decoded);
    }
    PURR_CHECK(purr_world_hash(&decoded) == purr_world_hash(&world));
    PURR_CHECK(purr_get_Lit(&decoded, LIT[4]).awakes == 1 && purr_get_Lit(&decoded, LIT[1]).enables == 2);
    purr_world_free(&decoded);
}
