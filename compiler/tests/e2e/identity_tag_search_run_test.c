// A search by the tag a field holds, for a game written in C# (compiler/csharp/tests/identity-tag-search, whose lowered
// Purr this is). `public string enemyTag = "Enemy";` read as a tag is kept as which of the game's tags it holds, a
// number, and `GameObject.FindGameObjectsWithTag(enemyTag)` goes through a query of each tag the code names, the one
// the field holds. Every number below is worked out by hand from the C#.
//
// The scene: turret A aiming at "Enemy" (the field's default) and turret B at "Boss" (given where it is made), both at
// the origin; creeps C1 at x = 9 and C2 at x = 12 ("Enemy", their `kind`'s default) and C3 at x = 10 ("Boss"), each
// taking its tag as it is made and walking a meter toward the turrets every tick. The creeps' methods run before the
// turrets' (Creep.cs before Turret.cs), so in tick t a turret sees C1 at 9 - t, C2 at 12 - t and C3 at 10 - t. A turret's
// range is 6. At the end of its fourth tick each turret's field changes: A's to "Boss", B's to "Enemy".
//
//   tick  A aims at  A's nearest  shortest  in range  count  letters  bossTicks   B aims at  B's nearest  shortest  in range  count  bossTicks
//   1     Enemy      none (C1 8)  0         0         2      5        0           Boss       none (C3 9)  0         0         1      1
//   2     Enemy      none (C1 7)  0         0         2      5        0           Boss       none (C3 8)  0         0         1      2
//   3     Enemy      C1           6         1         2      5        0           Boss       none (C3 7)  0         0         1      3
//   4     Enemy      C1           5         1         2      5        0           Boss       C3           6         1         1      4
//   5     Boss       C3           5         1         1      4        1           Enemy      C1           4         1         2      4
//   6     Boss       C3           4         1         1      4        2           Enemy      C1           3         2         2      4
//   7     Boss       C3           3         1         1      4        3           Enemy      C1           2         2         2      4
//   8     Boss       C3           2         1         1      4        4           Enemy      C1           1         2         2      4

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity TURRET_A, TURRET_B, C1, C2, C3;

// The scene is made as the world starts, the turrets first and then the creeps, each in the order it is spawned
static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_entity turrets[2] = {{0}}, creeps[3] = {{0}};
    int t = 0, c = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Turret(&world, e) && t < 2) turrets[t++] = e;
        if (purr_has_Creep(&world, e) && c < 3) creeps[c++] = e;
    }
    TURRET_A = turrets[0];
    TURRET_B = turrets[1];
    C1 = creeps[0];
    C2 = creeps[1];
    C3 = creeps[2];
}

typedef struct {
    UnityEngine_Tag aims; // The tag the turret's searches go by in the tick
    const purr_entity *nearest;
    float shortest;
    int in_range, count, letters, boss_ticks;
} seen;

// The one of the "Enemy"s a search for the first gives: the first in the order the simulation keeps its entities, which
// is not the order they were made in, and the same every tick and for either turret
static purr_entity first_enemy;

static void check(const purr_entity turret, const seen *want, const int tick)
{
    const Turret t = purr_get_Turret(&world, turret);
    PURR_CHECK(t.ticks == tick);
    // The field ends its fourth tick holding the other tag
    const UnityEngine_Tag other = want->aims == UnityEngine_Tag_Enemy ? UnityEngine_Tag_Boss : UnityEngine_Tag_Enemy;
    PURR_CHECK(t.enemyTag == (tick == 4 ? other : want->aims));
    PURR_CHECK(want->nearest ? purr_entity_equal(t.target, *want->nearest) : purr_entity_is_null(t.target));
    PURR_CHECK(want->nearest ? purr_entity_equal(t.targetCreep, *want->nearest) : purr_entity_is_null(t.targetCreep));
    PURR_CHECK(t.shortest == want->shortest);
    PURR_CHECK(t.inRange == want->in_range);
    PURR_CHECK(t.count == want->count);
    if (want->aims == UnityEngine_Tag_Enemy) {
        if (purr_entity_is_null(first_enemy)) first_enemy = t.first;
        PURR_CHECK(purr_entity_equal(t.first, C1) || purr_entity_equal(t.first, C2));
        PURR_CHECK(purr_entity_equal(t.first, first_enemy));
    } else {
        PURR_CHECK(purr_entity_equal(t.first, C3));
    }
    PURR_CHECK(t.letters == want->letters);
    PURR_CHECK(t.bossTicks == want->boss_ticks);
}

PURR_TEST(identity_tag_search_run_every_tick_by_hand)
{
    start();
    first_enemy = (purr_entity){0};
    PURR_REQUIRE(!purr_entity_is_null(TURRET_A) && !purr_entity_is_null(TURRET_B));
    PURR_REQUIRE(!purr_entity_is_null(C1) && !purr_entity_is_null(C2) && !purr_entity_is_null(C3));
    const UnityEngine_Tag E = UnityEngine_Tag_Enemy, B = UnityEngine_Tag_Boss;
    static const purr_entity *const none = NULL;
    const seen a[8] = {
        {E, none, 0, 0, 2, 5, 0}, {E, none, 0, 0, 2, 5, 0}, {E, &C1, 6, 1, 2, 5, 0}, {E, &C1, 5, 1, 2, 5, 0},
        {B, &C3, 5, 1, 1, 4, 1},  {B, &C3, 4, 1, 1, 4, 2},  {B, &C3, 3, 1, 1, 4, 3}, {B, &C3, 2, 1, 1, 4, 4},
    };
    const seen b[8] = {
        {B, none, 0, 0, 1, 4, 1}, {B, none, 0, 0, 1, 4, 2}, {B, none, 0, 0, 1, 4, 3}, {B, &C3, 6, 1, 1, 4, 4},
        {E, &C1, 4, 1, 2, 5, 4},  {E, &C1, 3, 2, 2, 5, 4},  {E, &C1, 2, 2, 2, 5, 4}, {E, &C1, 1, 2, 2, 5, 4},
    };
    for (int tick = 1; tick <= 8; tick++) {
        purr_world_tick(&world);
        check(TURRET_A, &a[tick - 1], tick);
        check(TURRET_B, &b[tick - 1], tick);
        // Each creep has the tag its `kind` gave it as it was made, and no other
        PURR_CHECK(purr_has_UnityEngine_Tags_Enemy(&world, C1) && !purr_has_UnityEngine_Tags_Boss(&world, C1));
        PURR_CHECK(purr_has_UnityEngine_Tags_Enemy(&world, C2) && !purr_has_UnityEngine_Tags_Boss(&world, C2));
        PURR_CHECK(purr_has_UnityEngine_Tags_Boss(&world, C3) && !purr_has_UnityEngine_Tags_Enemy(&world, C3));
        PURR_CHECK(purr_get_Creep(&world, C3).kind == B && purr_get_Creep(&world, C1).kind == E);
    }
}
