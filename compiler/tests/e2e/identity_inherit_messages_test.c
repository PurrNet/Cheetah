// Unity's messages on classes that derive from one another, as the C# front end lowers them
// (compiler/csharp/tests/identity-inherit-messages, whose expected Purr this game is): each entity runs the body its
// class has, whichever class declares it, in Unity's order. Each message stamps itself with a count the game keeps,
// so a stamp is the turn it ran in.
//
// Mover declares Awake, OnEnable, Start and Update, and a Pace of 1; Runner overrides Awake (base's, then its own
// `awoke`) and Update; Jogger overrides Pace alone, to 3; Sprinter, under Runner, overrides Start. Mover's file is
// written first, so a message of a class under it is written after Mover's OnEnable and Start: the order checked
// here is the messages', which the written order alone would not give.
#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then a Mover, a Runner, a Jogger, a Sprinter and the Track.
static purr_entity MOVER, RUNNER, JOGGER, SPRINTER;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    MOVER = purr_entity_in_slot(&world.entities, 1);
    RUNNER = purr_entity_in_slot(&world.entities, 2);
    JOGGER = purr_entity_in_slot(&world.entities, 3);
    SPRINTER = purr_entity_in_slot(&world.entities, 4);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

// Each entity has its class's component and those of the classes above it, and no other.
PURR_TEST(identity_inherit_messages_each_entity_is_its_class_and_those_above)
{
    start();
    PURR_CHECK(purr_has_Mover(&world, MOVER) && !purr_has_Runner(&world, MOVER) && !purr_has_Jogger(&world, MOVER));
    PURR_CHECK(purr_has_Mover(&world, RUNNER) && purr_has_Runner(&world, RUNNER) && !purr_has_Sprinter(&world, RUNNER));
    PURR_CHECK(purr_has_Mover(&world, JOGGER) && purr_has_Jogger(&world, JOGGER) && !purr_has_Runner(&world, JOGGER));
    PURR_CHECK(purr_has_Mover(&world, SPRINTER) && purr_has_Runner(&world, SPRINTER) && purr_has_Sprinter(&world, SPRINTER));
}

// Awake and OnEnable of each as it is spawned, in the order the spawns were recorded, each entity's OnEnable after
// its own class's Awake: Runner's for a Runner and for a Sprinter, though Mover's OnEnable is written before it.
PURR_TEST(identity_inherit_messages_onenable_runs_after_the_classs_own_awake)
{
    start();
    Mover mover = purr_get_Mover(&world, MOVER), runner = purr_get_Mover(&world, RUNNER);
    Mover jogger = purr_get_Mover(&world, JOGGER), sprinter = purr_get_Mover(&world, SPRINTER);
    PURR_CHECK(mover.awakeAt == 1 && mover.enabledAt == 2);
    PURR_CHECK(runner.awakeAt == 3 && runner.enabledAt == 4);
    PURR_CHECK(jogger.awakeAt == 5 && jogger.enabledAt == 6);
    PURR_CHECK(sprinter.awakeAt == 7 && sprinter.enabledAt == 8);
    // Runner's Awake ran for both, after the base's it calls
    PURR_CHECK(purr_get_Runner(&world, RUNNER).awoke == 30);
    PURR_CHECK(purr_get_Runner(&world, SPRINTER).awoke == 70);
}

// Then every Start, each after every Awake and OnEnable, once for each entity: Mover's for a Mover and a Runner,
// Mover's with Jogger's Pace for a Jogger, and Sprinter's own, which calls Mover's, for a Sprinter.
PURR_TEST(identity_inherit_messages_each_class_starts_once_with_its_own_start)
{
    start();
    Mover mover = purr_get_Mover(&world, MOVER), runner = purr_get_Mover(&world, RUNNER);
    Mover jogger = purr_get_Mover(&world, JOGGER), sprinter = purr_get_Mover(&world, SPRINTER);
    PURR_CHECK(mover.startedAt == 9 && mover.paced == 1);
    PURR_CHECK(runner.startedAt == 10 && runner.paced == 1);
    PURR_CHECK(jogger.startedAt == 11 && jogger.paced == 3);
    PURR_CHECK(sprinter.startedAt == 12 && sprinter.paced == 1);
    PURR_CHECK(purr_get_Sprinter(&world, SPRINTER).dashed == 12 + 70);
    PURR_CHECK(world.Stamps.next == 12); // Twelve messages, none run twice
}

// A [Simulate] Update once a tick for each entity, its class's: Runner's (and so Sprinter's) calls Mover's and
// strides; Jogger runs Mover's with its own Pace. Mover's reads the Track's lap through its static, Runner's call of
// it too.
PURR_TEST(identity_inherit_messages_update_is_the_classs_own)
{
    start();
    ticks(10);
    PURR_CHECK(purr_get_Mover(&world, MOVER).steps == 10);
    PURR_CHECK(purr_get_Mover(&world, RUNNER).steps == 10 && purr_get_Runner(&world, RUNNER).strides == 20);
    PURR_CHECK(purr_get_Mover(&world, JOGGER).steps == 30);
    PURR_CHECK(purr_get_Mover(&world, SPRINTER).steps == 10 && purr_get_Runner(&world, SPRINTER).strides == 20);
    PURR_CHECK(purr_get_Mover(&world, MOVER).laps == 4 && purr_get_Mover(&world, RUNNER).laps == 4);
    PURR_CHECK(purr_get_Mover(&world, JOGGER).laps == 4 && purr_get_Mover(&world, SPRINTER).laps == 4);
    // Each message of the start once, whatever ran after it
    PURR_CHECK(world.Stamps.next == 12 && purr_get_Mover(&world, SPRINTER).startedAt == 12);
}
