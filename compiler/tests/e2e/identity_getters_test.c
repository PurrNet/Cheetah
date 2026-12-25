// Properties whose `get` reaches what a method reaches, as the C# front end lowers them: a function each, handed
// what it reaches, and a read is the call (compiler/csharp/tests/identity-getters, whose expected Purr this game
// is), run. Every number is worked out by hand from the C#.
//
// A tick is a tenth of a second, and the clock reads 0 in the first (a tick's code reads the time the tick began at:
// 0.1 in the second, 0.2 in the third). The enemy (worth 3) leaves the match at the end of its third tick. The first
// tower is at (2, 3, 0) with a Health of 5, aims at the enemy and cools for 0.15 of a second; the second is at
// (1, 1, 0) with a Health of 2, aims at nothing, and its partner is the first. A Health loses one each tick, before a tower reads it. (The view, `Show`, is compiled and not run here.)
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
static purr_entity ENEMY, FIRST, SECOND;

static void start(void)
{
    purr_world_init(&world, 0.1f);
    ENEMY = purr_entity_in_slot(&world.entities, 1);
    FIRST = purr_entity_in_slot(&world.entities, 2);
    SECOND = purr_entity_in_slot(&world.entities, 3);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Tower first(void)
{
    return purr_get_Tower(&world, FIRST);
}

static Tower second(void)
{
    return purr_get_Tower(&world, SECOND);
}

// Each `get` reads what its code names: the reference, the Transform, another component, the clock, a method
PURR_TEST(identity_getters_a_get_reads_what_a_method_would)
{
    start();
    PURR_REQUIRE(purr_has_Enemy(&world, ENEMY) && purr_has_Tower(&world, FIRST) && purr_has_Tower(&world, SECOND));
    ticks(2);
    const Tower f = first(), s = second();
    PURR_CHECK(f.has == 1 && s.has == 0);         // HasTarget: the enemy is there; the second aims at nothing
    PURR_CHECK(f.place == 5.0f && s.place == 2.0f); // Position.x + Height: 2 + 3, and 1 + 1
    PURR_CHECK(f.dead == 0 && s.dead == 1);       // IsDead: a Health of 3, and one of 0
    PURR_CHECK(f.cooled == 0 && s.cooled == 0);   // Cooled: the second tick's 0.1 is short of 0.15
    PURR_CHECK(f.twice == 0 && f.level == 1 && s.level == 0);
    PURR_CHECK(f.can == 0 && f.shots == 0);       // CanShoot: not cooled
    PURR_CHECK(f.sum == 3 && s.sum == -1);        // TargetWorth + Twice: the enemy's 3; -1 for no target
    PURR_CHECK(f.me == 1 && s.me == 1);           // Me is the entity
    PURR_CHECK(f.weighed == 1 && s.weighed == 1); // Weighed hands the object on: shots + 1
    PURR_CHECK(f.guard == 3 && s.guard == 0);     // Guard: the Health it is asked for
    PURR_CHECK(f.armed == 1 && s.armed == 1);     // One row has a target
}

// Through a reference, the `get` is handed that entity's component, and reads this tick's values of it
PURR_TEST(identity_getters_a_get_through_a_reference_is_the_other_entitys)
{
    start();
    ticks(2);
    Tower f = first(), s = second();
    PURR_CHECK(f.partnerHas == 0 && f.partnerLevel == -1 && f.maybe == -2 && f.partnerGuard == -3); // No partner
    PURR_CHECK(s.partnerHas == 1 && s.partnerLevel == 1 && s.maybe == 3 && s.partnerGuard == 3);
    PURR_CHECK(f.bare == 0 && s.bare == 1);       // With no test: a partner that isn't there is zeros, and has no target
    // The third tick: the clock reads 0.2, past the 0.15, and the first tower shoots
    ticks(1);
    f = first();
    s = second();
    PURR_CHECK(f.cooled == 1 && s.cooled == 1);
    PURR_CHECK(f.can == 1 && f.shots == 1);
    PURR_CHECK(f.twice == 0);                     // Read before the shot
    PURR_CHECK(f.sum == 5);                       // ...and after it: 3 + 2
    PURR_CHECK(f.weighed == 2 && f.guard == 2);
    PURR_CHECK(s.can == 0);                       // Cooled, and nothing to aim at
    PURR_CHECK(s.partnerLevel == 1 && s.partnerGuard == 2);
}

// The enemy is gone: each `get` that asks of it says so, the partner's too
PURR_TEST(identity_getters_a_get_says_the_entity_is_gone)
{
    start();
    ticks(4);
    PURR_REQUIRE(!purr_has_Enemy(&world, ENEMY));
    const Tower f = first(), s = second();
    PURR_CHECK(f.has == 0 && f.level == 0 && f.can == 0 && f.shots == 1);
    PURR_CHECK(f.twice == 2 && f.sum == 1);       // -1 for the target that is gone, and 2
    PURR_CHECK(f.guard == 1 && f.armed == 0 && s.armed == 0);
    PURR_CHECK(s.partnerHas == 0 && s.partnerLevel == 0 && s.maybe == -1 && s.partnerGuard == 1);
}

// A `get` of statements: the first `return` that holds
PURR_TEST(identity_getters_a_get_of_statements_returns_where_its_code_does)
{
    start();
    Tower f = first();
    f.shots = 3;
    purr_set_Tower(&world, FIRST, f);
    ticks(1);
    f = first();
    PURR_CHECK(f.level == 2 && f.twice == 6 && f.weighed == 4 && f.sum == 9);
    PURR_CHECK(second().partnerLevel == 2);
}
