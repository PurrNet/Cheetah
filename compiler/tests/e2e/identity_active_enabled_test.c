// Unity's `enabled` of a script the simulation turns off and on, as the C# front end lowers it
// (compiler/csharp/tests/identity-active-enabled, whose expected Purr this game is, with the three scripts saved disabled
// the bake would add, e2e/identity_active_enabled_baked.purr): its Update left out while it is off and its object's
// other script not, `OnDisable` and `OnEnable` once a turn that changes something, its coroutine kept, a script
// saved off woken with its object and started as it is first enabled, and one that turns itself off as it wakes.
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The Glow with each mark: 1 to 3 and 6 made by the Setup, 4, 5 and 7 saved disabled
static purr_entity GLOW[8];

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 8; i++) GLOW[i] = (purr_entity){0};
    for (uint32_t slot = 1; slot < 16; slot++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, slot);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Glow(&world, e)) continue;
        const int mark = purr_get_Glow(&world, e).mark;
        if (mark >= 1 && mark <= 7) GLOW[mark] = e;
    }
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Glow glow(int mark) { return purr_get_Glow(&world, GLOW[mark]); }
static int body(int mark) { return purr_get_Body(&world, GLOW[mark]).ticks; }

static Toggler toggler(void)
{
    for (uint32_t slot = 1; slot < 16; slot++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, slot);
        if (purr_entity_alive(&world.entities, e) && purr_has_Toggler(&world, e)) return purr_get_Toggler(&world, e);
    }
    return (Toggler){0};
}

// Made on: Awake, OnEnable and Start. Saved disabled on an object that is on: its Awake, as Unity sends a script that
// is off whose object is on, and no OnEnable, Start or Update; its object's other script runs. On an object saved off:
// nothing, and neither script's Update.
PURR_TEST(identity_active_enabled_made_and_saved_off)
{
    start();
    for (int mark = 1; mark <= 5; mark++) PURR_REQUIRE(purr_entity_alive(&world.entities, GLOW[mark]));
    for (int mark = 1; mark <= 3; mark++) {
        const Glow g = glow(mark);
        PURR_CHECK(g.awakes == 1 && g.enables == 1 && g.starts == 1 && g.disables == 0);
        PURR_CHECK(g.awakeAt < g.enabledAt && g.enabledAt < g.startedAt);
    }
    PURR_CHECK(glow(4).awakes == 1 && glow(4).enables == 0 && glow(4).starts == 0);
    PURR_CHECK(glow(5).awakes == 0 && glow(5).enables == 0 && glow(5).starts == 0);
    ticks(2);
    PURR_CHECK(glow(1).updates == 2 && body(1) == 2);
    PURR_CHECK(glow(4).updates == 0 && body(4) == 2 && glow(4).pulses == 0);
    PURR_CHECK(glow(5).updates == 0 && body(5) == 0);
}

// Turned off through a reference: OnDisable once, though it is turned off again the next tick; no Update while it is
// off, where its object's other script and its coroutine go on; read off from the tick after. Turned on: OnEnable once,
// no second Start, and its Update again from the tick after.
PURR_TEST(identity_active_enabled_off_and_on)
{
    start();
    ticks(3);
    Glow a = glow(1);
    PURR_CHECK(a.disables == 1 && a.enables == 1 && a.updates == 3);
    PURR_CHECK(purr_has_Glow_Disabled(&world, GLOW[1]));
    const int pulsed = a.pulses;
    ticks(3);
    a = glow(1);
    PURR_CHECK(a.disables == 1 && a.enables == 2 && a.starts == 1 && a.updates == 3);
    PURR_CHECK(a.disabledAt < a.enabledAt);
    PURR_CHECK(a.pulses == pulsed + 3); // Unity's coroutines go on while their script is off
    PURR_CHECK(body(1) == 6);
    PURR_CHECK(toggler().seenOff == 3); // In ticks 4 to 6
    ticks(1);
    a = glow(1);
    PURR_CHECK(a.enables == 2 && a.updates == 4);
    PURR_CHECK(toggler().bothOn == 4); // Ticks 1 to 3, and 7
}

// Turned by a value every tick: OnDisable as it first goes off, OnEnable as it first comes on, and nothing for the
// turns that change nothing.
PURR_TEST(identity_active_enabled_by_a_value)
{
    start();
    ticks(9);
    Glow b = glow(2);
    PURR_CHECK(b.enables == 1 && b.disables == 0 && b.updates == 9);
    ticks(1);
    b = glow(2);
    PURR_CHECK(b.disables == 1 && b.updates == 10);
    ticks(3);
    b = glow(2);
    PURR_CHECK(b.disables == 1 && b.enables == 2 && b.updates == 10);
    PURR_CHECK(toggler().bOff == 3); // In ticks 11 to 13
    ticks(1);
    PURR_CHECK(glow(2).updates == 11);
}

// Turned off by its own Update; turned on again by another, and off; destroyed while it is off: OnDestroy and no
// OnDisable.
PURR_TEST(identity_active_enabled_itself_and_destroyed)
{
    start();
    ticks(2);
    Glow c = glow(3);
    PURR_CHECK(c.updates == 2 && c.disables == 1);
    ticks(6);
    c = glow(3);
    PURR_CHECK(c.updates == 2 && c.enables == 2 && c.starts == 1);
    ticks(3);
    c = glow(3);
    PURR_CHECK(c.updates == 5 && c.disables == 2); // Ticks 9 to 11
    PURR_CHECK(world.Stamps.disables == 5); // The Glow 1's, the Glow 2's, the Glow 6's as it woke, and these two
    ticks(3);
    PURR_CHECK(!purr_entity_alive(&world.entities, GLOW[3]));
    PURR_CHECK(world.Stamps.destroyed == 3 && world.Stamps.disables == 5);
}

// Saved disabled on an object that is on, and enabled: OnEnable, then Start, then its Update from the tick after.
PURR_TEST(identity_active_enabled_saved_off_enabled)
{
    start();
    ticks(5);
    Glow d = glow(4);
    PURR_CHECK(d.awakes == 1 && d.enables == 1 && d.starts == 1 && d.updates == 0);
    PURR_CHECK(d.awakeAt < d.enabledAt && d.enabledAt < d.startedAt);
    PURR_CHECK(!purr_has_Glow_Disabled(&world, GLOW[4]) && !purr_has_Glow_Unstarted(&world, GLOW[4]));
    ticks(2);
    d = glow(4);
    PURR_CHECK(d.updates == 2 && d.starts == 1 && d.pulses == 3);
}

// Saved disabled on an object saved off: woken as its object is turned on (Awake, which Unity sends a script that is
// off), its object's other script runs; neither OnEnable nor Start until the script is enabled, then both.
PURR_TEST(identity_active_enabled_saved_off_woken)
{
    start();
    ticks(7);
    Glow e = glow(5);
    PURR_CHECK(e.awakes == 1 && e.enables == 0 && e.starts == 0);
    PURR_CHECK(purr_has_Glow_Unstarted(&world, GLOW[5]) && !purr_has_UnityEngine_Unawoken(&world, GLOW[5]));
    ticks(1);
    PURR_CHECK(body(5) == 1 && glow(5).updates == 0);
    ticks(1);
    e = glow(5);
    PURR_CHECK(e.awakes == 1 && e.enables == 1 && e.starts == 1 && e.updates == 0);
    PURR_CHECK(e.awakeAt < e.enabledAt && e.enabledAt < e.startedAt);
    ticks(1);
    PURR_CHECK(glow(5).updates == 1);
}

// What is off is the match's: a packed world taken while the Glow 1 is off and the Glow 4 never started goes on as the
// world does, to the same hash, and starts the Glow 4 as it does.
PURR_TEST(identity_active_enabled_in_a_snapshot)
{
    static purr_world decoded;
    start();
    ticks(4);
    PURR_REQUIRE(purr_has_Glow_Disabled(&world, GLOW[1]) && purr_has_Glow_Unstarted(&world, GLOW[4]));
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
    PURR_CHECK(purr_get_Glow(&decoded, GLOW[4]).starts == 1 && purr_get_Glow(&decoded, GLOW[1]).enables == 2);
    purr_world_free(&decoded);
}

// Turned off by itself as it wakes (in its own EarlySpawned): it hears its Awake, then OnEnable and OnDisable, and
// neither Start, its Update nor its coroutine until it is enabled, in tick 16. Unity's would hear none of OnEnable and
// OnDisable until then either.
PURR_TEST(identity_active_enabled_off_as_it_wakes)
{
    start();
    PURR_REQUIRE(purr_entity_alive(&world.entities, GLOW[6]));
    Glow f = glow(6);
    PURR_CHECK(f.awakes == 1 && f.enables == 1 && f.disables == 1 && f.starts == 0);
    PURR_CHECK(f.awakeAt < f.enabledAt && f.enabledAt < f.disabledAt);
    PURR_CHECK(purr_has_Glow_Disabled(&world, GLOW[6]));
    ticks(3);
    f = glow(6);
    PURR_CHECK(f.updates == 0 && f.pulses == 0 && f.starts == 0 && body(6) == 3);
    ticks(12);
    PURR_CHECK(glow(6).starts == 0 && glow(6).updates == 0);
    ticks(1);
    f = glow(6);
    PURR_CHECK(f.awakes == 1 && f.enables == 2 && f.starts == 1 && f.enabledAt < f.startedAt);
    ticks(2);
    f = glow(6);
    PURR_CHECK(f.starts == 1 && f.updates == 2 && f.pulses == 3);
}

// Saved disabled, and enabled by itself as it wakes, before what the engine sends an entity as it is made has come:
// each of its messages once.
PURR_TEST(identity_active_enabled_on_as_it_wakes)
{
    start();
    PURR_REQUIRE(purr_entity_alive(&world.entities, GLOW[7]));
    Glow g = glow(7);
    PURR_CHECK(g.awakes == 1 && g.enables == 1 && g.disables == 0 && g.starts == 1);
    PURR_CHECK(g.awakeAt < g.enabledAt && g.enabledAt < g.startedAt);
    PURR_CHECK(!purr_has_Glow_Disabled(&world, GLOW[7]) && !purr_has_Glow_Unstarted(&world, GLOW[7]));
    ticks(3);
    g = glow(7);
    PURR_CHECK(g.starts == 1 && g.updates == 3);
}
