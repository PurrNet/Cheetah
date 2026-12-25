// Unity's messages under their own names, as the C# front end lowers them (compiler/csharp/tests/identity-messages,
// whose expected Purr this game is): what order a developer gets, run. Each message stamps itself with a count the
// game keeps, so a stamp is the turn it ran in.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, the Greeter and the Listener its Setup spawns, then the
// Sprout the Greeter's Awake spawns as the Greeter's own spawn is applied.
static purr_entity GREETER, LISTENER, SPROUT;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    GREETER = purr_entity_in_slot(&world.entities, 1);
    LISTENER = purr_entity_in_slot(&world.entities, 2);
    SPROUT = purr_entity_in_slot(&world.entities, 3);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

// Two objects that read each other in Start, both ways round: the one spawned first reads the one spawned after it,
// which a single pass over each entity would have shown not yet awake.
PURR_TEST(identity_messages_every_awake_runs_before_any_start)
{
    start();
    PURR_REQUIRE(purr_has_Greeter(&world, GREETER) && purr_has_Listener(&world, LISTENER) && purr_has_Sprout(&world, SPROUT));
    Greeter greeter = purr_get_Greeter(&world, GREETER);
    Listener listener = purr_get_Listener(&world, LISTENER);
    Sprout sprout = purr_get_Sprout(&world, SPROUT);
    // Awake and OnEnable of each as it is spawned, in the order the spawns were recorded: the Greeter, the Listener,
    // then the Sprout, which the Greeter's Awake spawned behind them
    PURR_CHECK(greeter.awakeAt == 1);
    PURR_CHECK(greeter.enabledAt == 2); // OnEnable after its own Awake, though the class declares it first
    PURR_CHECK(listener.awakeAt == 3);
    PURR_CHECK(sprout.awakeAt == 4);
    // Then every Start, in the same order, each after every Awake
    PURR_CHECK(greeter.startedAt == 5);
    PURR_CHECK(listener.startedAt == 6);
    PURR_CHECK(sprout.startedAt == 7);
    PURR_CHECK(greeter.heard == 1);    // The Listener was awake, though spawned after the Greeter
    PURR_CHECK(greeter.sprouted == 4); // ...and so was what the Greeter's own Awake spawned
    PURR_CHECK(listener.heard == 1);   // The other way round: the Greeter's Awake had stamped itself 1
    PURR_CHECK(world.Stamps.next == 6); // The Sprout's Start stamps itself with the turn it would be
}

// Start is of the tick the entity is made in: no Update of it comes first.
PURR_TEST(identity_messages_start_runs_before_the_first_update)
{
    start();
    Greeter greeter = purr_get_Greeter(&world, GREETER);
    PURR_CHECK(greeter.startedAt == 5 && greeter.updates == 0 && greeter.steps == 0);
    ticks(1);
    greeter = purr_get_Greeter(&world, GREETER);
    PURR_CHECK(greeter.updates == 1 && greeter.steps == 1);
    PURR_CHECK(greeter.awakeAt == 1 && greeter.startedAt == 5); // Once each
}

// A [Simulate] Update runs once a tick, and Time.deltaTime in it is the tick's length.
PURR_TEST(identity_messages_update_runs_once_a_tick)
{
    start();
    ticks(30);
    Greeter greeter = purr_get_Greeter(&world, GREETER);
    PURR_CHECK(greeter.updates == 30 && greeter.steps == 30);
    Transform transform = purr_get_Transform(&world, GREETER);
    // speed 2 for 30 ticks of 1/30 second
    PURR_CHECK(transform.localPosition.x > 1.999f && transform.localPosition.x < 2.001f);
}

// A Start that waits goes on from where it was, as a coroutine Start does in Unity.
PURR_TEST(identity_messages_an_async_start_waits)
{
    start();
    // It started as the entity was made, before the first tick: two ticks' wait ends with the third tick, as a
    // coroutine started in Unity's Start that yields two frames goes on after the third Update
    ticks(2);
    PURR_CHECK(purr_get_Sprout(&world, SPROUT).grown == 0);
    ticks(1);
    PURR_CHECK(purr_get_Sprout(&world, SPROUT).grown == 1);
}

// OnDisable and OnDestroy as the entity goes, in Unity's order, its fields still there to read.
PURR_TEST(identity_messages_on_disable_then_on_destroy)
{
    start();
    ticks(2);
    PURR_CHECK(purr_entity_alive(&world.entities, LISTENER));
    PURR_CHECK(world.Stamps.disabledAt == 0 && world.Stamps.destroyedAt == 0);
    ticks(1); // Its third Update destroys it
    PURR_CHECK(!purr_entity_alive(&world.entities, LISTENER));
    PURR_CHECK(world.Stamps.disabledAt == 7);
    PURR_CHECK(world.Stamps.destroyedAt == 8);
    PURR_CHECK(world.Stamps.lastAge == 3);
    ticks(5);
    PURR_CHECK(world.Stamps.next == 8); // Nothing ran again
}
