// `[Simulate] void LateUpdate()` as the C# front end lowers it (compiler/csharp/tests/identity-late, whose expected Purr
// this game is): once a tick, after every Update and FixedUpdate of the tick, as Unity runs it after every object's
// Update of the frame. The Follower's and the Clamp's files come before the Leader's, and the Clamp declares its
// LateUpdate before its Update: in the files' order each LateUpdate would run first. Each method stamps the turn it
// ran in with a count the game keeps.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then the Leader, the Follower, the Clamp, the Walker and
// the Hopper its Setup spawns.
static purr_entity LEADER, FOLLOWER, CLAMP, WALKER, HOPPER;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    LEADER = purr_entity_in_slot(&world.entities, 1);
    FOLLOWER = purr_entity_in_slot(&world.entities, 2);
    CLAMP = purr_entity_in_slot(&world.entities, 3);
    WALKER = purr_entity_in_slot(&world.entities, 4);
    HOPPER = purr_entity_in_slot(&world.entities, 5);
}

static int most(int a, int b) { return a > b ? a : b; }

// Each tick, both LateUpdates stamp themselves after every Update and FixedUpdate that stamps.
PURR_TEST(identity_late_runs_after_every_update_of_the_tick)
{
    start();
    PURR_REQUIRE(purr_has_Leader(&world, LEADER) && purr_has_Follower(&world, FOLLOWER) && purr_has_Clamp(&world, CLAMP));
    for (int tick = 1; tick <= 6; tick++) {
        purr_world_tick(&world);
        Leader leader = purr_get_Leader(&world, LEADER);
        Follower follower = purr_get_Follower(&world, FOLLOWER);
        Clamp clamp = purr_get_Clamp(&world, CLAMP);
        const int updates = most(most(leader.updateAt, leader.fixedAt), clamp.updateAt);
        PURR_CHECK(world.Stamps.next == 5 * tick); // Five stamps a tick, each once
        PURR_CHECK(updates == 5 * tick - 2);      // ...the three Updates' first
        PURR_CHECK(most(follower.lateAt, clamp.lateAt) == 5 * tick);
        PURR_CHECK(follower.lateAt > updates && clamp.lateAt > updates);
    }
}

// A follower reads where its leader went this tick, not the tick before.
PURR_TEST(identity_late_reads_this_ticks_update)
{
    start();
    for (int tick = 1; tick <= 5; tick++) {
        purr_world_tick(&world);
        PURR_CHECK(purr_get_Leader(&world, LEADER).x == (float)tick);
        PURR_CHECK(purr_get_Follower(&world, FOLLOWER).seen == (float)tick);
    }
}

// A clamp applied after the move holds at the end of every tick, though the move goes past it each time.
PURR_TEST(identity_late_clamps_after_the_move)
{
    start();
    for (int tick = 1; tick <= 6; tick++) {
        purr_world_tick(&world);
        const float height = purr_get_Clamp(&world, CLAMP).height;
        PURR_CHECK(height == (float)(tick < 3 ? tick : 3));
    }
}

// The Updates of a class and of the class under it that overrides it each run once a tick, as before.
PURR_TEST(identity_late_leaves_the_updates_it_waits_for_as_they_were)
{
    start();
    for (int tick = 0; tick < 4; tick++) purr_world_tick(&world);
    PURR_CHECK(purr_get_Walker(&world, WALKER).steps == 4);
    PURR_CHECK(purr_get_Walker(&world, HOPPER).steps == 4);
    PURR_CHECK(purr_get_Hopper(&world, HOPPER).hops == 4);
}
