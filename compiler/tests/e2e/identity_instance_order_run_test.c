// `Instance = this;` in an unmarked `Awake`, seen where Unity's `Awake` would have run first, for a game written in C#
// (compiler/csharp/tests/identity-instance-order, whose lowered Purr this is). The scene makes a member, a manager whose
// `Awake` keeps `Manager.Instance` behind the guard, a second manager the guard destroys, a board whose [On<T>] method of
// `EarlySpawned` keeps `Board.Instance`, and a second member. The first manager's own [On<T>] methods of `EarlySpawned`
// and `Enabled` find `Instance` set to it, as Unity runs `Awake` before the object's other moments; every member's
// `Start` (`Spawned`) finds both singletons, the one made before them as the one made after.

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity FIRST, SECOND, ONE, OTHER, BOARD;

// The scene is made as the world starts, each in the order it is spawned: member, manager, manager, board, member
static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    FIRST = purr_entity_in_slot(&world.entities, 1);
    ONE = purr_entity_in_slot(&world.entities, 2);
    OTHER = purr_entity_in_slot(&world.entities, 3);
    BOARD = purr_entity_in_slot(&world.entities, 4);
    SECOND = purr_entity_in_slot(&world.entities, 5);
}

PURR_TEST(identity_instance_order_run_awake_is_seen_first)
{
    start();
    PURR_REQUIRE(purr_has_Member(&world, FIRST) && purr_has_Member(&world, SECOND));
    PURR_REQUIRE(purr_has_Manager(&world, ONE) && purr_has_Board(&world, BOARD));
    for (int tick = 0; tick <= 3; tick++) {
        if (tick > 0) purr_world_tick(&world);
        // The guard kept the first manager and destroyed the second
        PURR_CHECK(purr_entity_equal(world.ManagerStatics.Instance, ONE));
        PURR_CHECK(!purr_has_Manager(&world, OTHER));
        PURR_CHECK(purr_entity_equal(world.BoardStatics.Instance, BOARD));
        // Its own [On<T>] methods of its making ran after the line
        const Manager one = purr_get_Manager(&world, ONE);
        PURR_CHECK(one.wokeAsOne == 1);
        PURR_CHECK(one.enabledAsOne == 1);
        // Each member's Start found both, the one made before them too, once each
        PURR_CHECK(one.members == 2);
        PURR_CHECK(purr_get_Board(&world, BOARD).members == 2);
        PURR_CHECK(purr_get_Member(&world, FIRST).joinedManager == 1 && purr_get_Member(&world, FIRST).joinedBoard == 1);
        PURR_CHECK(purr_get_Member(&world, SECOND).joinedManager == 1 && purr_get_Member(&world, SECOND).joinedBoard == 1);
    }
    purr_world_free(&world);
}
