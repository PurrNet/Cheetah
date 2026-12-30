// Objects that are off and what is under them, for a game written in C# (compiler/csharp/tests/identity-active-children,
// whose lowered Purr this is, with its objects.tprefab for what Unity's bake writes of the tree and
// identity_active_children_scene.purr for the scene that holds the Level). Every message below is Unity's, as Unity
// 6000.0.85f2 sent them to the same changes of plain objects (unity/Identities/Assets/Tests/Play/UnityActiveTests.cs),
// but two: ticks 9 and 10's, where a child is destroyed in the tick its parent is turned off. Its OnDestroy comes as
// the code destroys it, and Unity's as the frame ends, after the parent's OnDisable (unity/dev.purrnet.cheetah/Documentation~/active.md, what differs).
//
// The tree, each Node numbered: Root (1, with the Driver), A (2) with A1 (3) and A2 (4, saved off by itself) with A21
// (5) and A22 (6, saved off by itself) under it, B (7, saved off) with B1 (8), C (9), and D to H (10, 12, 14, 16, 18),
// each with one child (11, 13, 15, 17, 19). A Crate (20) has a Lid (21). Every message any Node hears goes in its
// statics' `said`, as the number and the message: 1 Awake, 2 OnEnable, 3 OnDisable, 4 Start, 5 OnDestroy. The
// Driver's tick k reads first and changes the tree after; what each tick's changes send is heard as that tick ends.

#include "game.h"
#include "purr_test.h"

#include <stdio.h>

static purr_world world;

static purr_entity node(const int n)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_entity_alive(&world.entities, e) && purr_has_Node(&world, e) && purr_get_Node(&world, e).n == n) return e;
    }
    return (purr_entity){0};
}

static bool driver(Driver *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Driver(&world, e)) continue;
        *out = purr_get_Driver(&world, e);
        return true;
    }
    return false;
}

static int32_t said_count(void)
{
    return (int32_t)purr_list_count(world.NodeStatics.said);
}

static int32_t said_at(const int32_t i)
{
    const int32_t *at = purr_list_at(world.NodeStatics.said, i, sizeof *at);
    return at ? *at : -1;
}

// Whether the messages heard from `from` on are `expected`, in order: printed where they aren't
static bool heard(const int tick, const int32_t from, const int32_t *expected, const int32_t count)
{
    bool same = said_count() - from == count;
    for (int32_t i = 0; same && i < count; i++) same = said_at(from + i) == expected[i];
    if (!same) {
        printf("    tick %d heard:", tick);
        for (int32_t i = from; i < said_count(); i++) printf(" %d", said_at(i));
        printf("\n");
    }
    return same;
}

#define HEARD(tick, from, ...) \
    do { \
        static const int32_t expected_[] = {__VA_ARGS__}; \
        PURR_CHECK(heard(tick, from, expected_, (int32_t)(sizeof expected_ / sizeof expected_[0]))); \
    } while (0)

#define HEARD_NOTHING(tick, from) PURR_CHECK(heard(tick, from, NULL, 0))

static bool gone(const int n)
{
    const purr_entity e = node(n);
    return e.birth == 0 && e.lineage == 0;
}

static bool off(const int n)
{
    return purr_has_UnityEngine_Inactive(&world, node(n));
}

static bool off_itself(const int n)
{
    return purr_has_UnityEngine_InactiveSelf(&world, node(n));
}

static Node of(const int n)
{
    return purr_get_Node(&world, node(n));
}

// Ticks until the Driver has run `k` times, and what was heard from then
static int32_t to_tick(const int k)
{
    Driver d = {0};
    const int32_t from = said_count();
    purr_world_tick(&world);
    PURR_CHECK(driver(&d) && d.ticks == k);
    return from;
}

PURR_TEST(identity_active_children_turns_go_down)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Driver d = {0};
    // The scene's Level makes the tree as the first tick ends: the ticks until the Driver has run once count for
    // nothing but what the tree heard as it was made
    for (int i = 0; i < 4 && !(driver(&d) && d.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(driver(&d) && d.ticks == 1);
    // Made: every object that is on woke, was enabled and started; A2 and what is under it, and B and B1, nothing
    for (int n = 1; n <= 19; n++) {
        const bool saved_off = n >= 4 && n <= 8;
        PURR_CHECK(off(n) == saved_off);
        PURR_CHECK(of(n).awakes == (saved_off ? 0 : 1) && of(n).enables == (saved_off ? 0 : 1) && of(n).starts == (saved_off ? 0 : 1));
        PURR_CHECK(purr_has_UnityEngine_Unawoken(&world, node(n)) == saved_off);
    }

    // 2: A off. A1 under it is off and hears its OnDisable before A's, as Unity's children do; A2 is off by itself, and
    // it and what is under it hear nothing and stay as they were
    int32_t from = to_tick(2);
    HEARD(2, from, 33, 23);
    PURR_CHECK(off(2) && off_itself(2) && off(3) && !off_itself(3));
    PURR_CHECK(off(4) && off_itself(4) && off(5) && !off_itself(5) && off(6) && off_itself(6));
    PURR_CHECK(purr_has_UnityEngine_Unawoken(&world, node(5)));

    // 3: A on, and A1 with it; A2 stays off, and what is under it. The Driver read A1 as the tick began: off in the
    // scene, on by itself
    from = to_tick(3);
    HEARD(3, from, 22, 32);
    driver(&d);
    PURR_CHECK(!d.a1Here && d.a1Self);
    PURR_CHECK(!off(2) && !off(3) && off(4) && off(5) && off(6));
    PURR_CHECK(of(3).updates == 2); // its Update ran in ticks 1 and 2, and not in 3: it was off as the tick began

    // 4: B, saved off and never woken, on: B and B1 under it wake and are enabled, each in turn, and start after
    from = to_tick(4);
    HEARD(4, from, 71, 72, 81, 82, 74, 84);
    driver(&d);
    PURR_CHECK(d.a1Here && d.a1Self);
    PURR_CHECK(!off(7) && !off(8) && !purr_has_UnityEngine_Unawoken(&world, node(8)));

    // 5: C under A2, which is off: C is off, and hears its OnDisable
    from = to_tick(5);
    HEARD(5, from, 93);
    PURR_CHECK(off(9) && !off_itself(9));

    // 6: C back out from under A2: on again
    from = to_tick(6);
    HEARD(6, from, 92);
    driver(&d);
    PURR_CHECK(!d.cHere);
    PURR_CHECK(!off(9));

    // 7: D off, then D1 moved from under it to the root, in one tick: D1 is off with D (its OnDisable first) and on
    // again where it goes
    from = to_tick(7);
    HEARD(7, from, 113, 103, 112);
    driver(&d);
    PURR_CHECK(d.cHere);
    PURR_CHECK(off(10) && !off(11));

    // 8: E1 moved from under E to the root, then E off: E1 is no longer under it, and hears nothing
    from = to_tick(8);
    HEARD(8, from, 123);
    PURR_CHECK(off(12) && !off(13));

    // 9: F off, then F1 under it destroyed: F1's OnDisable and OnDestroy as it goes, then F's OnDisable (Unity: F1's
    // OnDisable, F's, and F1's OnDestroy as the frame ends)
    from = to_tick(9);
    HEARD(9, from, 153, 155, 143);
    PURR_CHECK(off(14) && purr_entity_alive(&world.entities, node(14)) && gone(15));

    // 10: G1 destroyed, then G off: G1's OnDisable and OnDestroy as it goes, then G's (Unity: G1's OnDisable, G's, as G1
    // is still there until the frame ends, and G1's OnDestroy then)
    from = to_tick(10);
    HEARD(10, from, 173, 175, 163);
    PURR_CHECK(off(16) && gone(17));

    // 11: H off and on again in one tick: H1 and H hear OnDisable, then H and H1 OnEnable, and are on
    from = to_tick(11);
    HEARD(11, from, 193, 183, 182, 192);
    PURR_CHECK(!off(18) && !off(19) && !off_itself(18));

    // 12: a Crate made and turned off at once: it and its Lid wake and are enabled as they are made, and both hear
    // their OnDisable, the Lid's first; neither starts
    from = to_tick(12);
    HEARD(12, from, 201, 202, 211, 212, 213, 203);
    PURR_CHECK(off(20) && off(21) && of(20).starts == 0 && of(21).starts == 0);

    // 13: the Crate on: both enabled, then started
    from = to_tick(13);
    HEARD(13, from, 202, 212, 204, 214);
    PURR_CHECK(!off(20) && !off(21) && of(20).starts == 1 && of(21).starts == 1);

    // 14: A22 on by itself under A2, which is off: on by itself, still off in the scene, never woken
    from = to_tick(14);
    HEARD_NOTHING(14, from);
    PURR_CHECK(!off_itself(6) && off(6) && purr_has_UnityEngine_Unawoken(&world, node(6)));

    // 15: A2 on: A2, A21 and A22 wake and are enabled in Unity's order, and start after. The Driver read A22 as the
    // tick began: on by itself, off in the scene
    from = to_tick(15);
    HEARD(15, from, 41, 42, 51, 52, 61, 62, 44, 54, 64);
    driver(&d);
    PURR_CHECK(d.a22Self && !d.a22Here);
    PURR_CHECK(!off(4) && !off(5) && !off(6));
    PURR_CHECK(of(5).updates == 0);

    // 16: a Sleeper (22, saved off) with a Dream (23) under it, made and turned on at once: both wake, are enabled, and
    // start once, though what the engine sends each as it's made comes after the turn, when they are on
    from = to_tick(16);
    HEARD(16, from, 221, 222, 231, 232, 224, 234);
    PURR_CHECK(of(5).updates == 1 && !off(22) && !off(23));

    // 17: ...and another made under the root
    from = to_tick(17);
    HEARD(17, from, 221, 222, 231, 232, 224, 234);

    // 18: a Crate made, off and on again at once: enabled twice, started once
    from = to_tick(18);
    HEARD(18, from, 201, 202, 211, 212, 213, 203, 202, 212, 204, 214);
    from = to_tick(19);
    HEARD_NOTHING(19, from);
    purr_world_free(&world);
}
