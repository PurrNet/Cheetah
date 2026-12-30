// What is above the objects at the top of a Unity scene, in a game written in C# (compiler/csharp/tests/
// identity-scene-top, whose lowered Purr this is, with its bake.purr for what Unity's build declares, its objects.tprefab
// for the scene Yard, and identity_scene_top_scene.purr for the scene's making). Their parent is none and each is its own
// root, though the match has the scene's own entity above them; one in a plain GameObject has something above it, as in
// Unity.
//
// The Yard: crates A (1) and B (2) at the top, a Rig (3) at the top with C (4) under it, and F (7) in a plain GameObject.
// The Hand makes a Loose (5), with Top (6) under it, and moves B and F: what its tick k moves, tick k + 1 reads.

#include "game.h"
#include "purr_test.h"

#include <string.h>

static purr_world world;

static purr_entity numbered(const int n)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_entity_alive(&world.entities, e) && purr_has_Crate(&world, e) && purr_get_Crate(&world, e).n == n) return e;
    }
    return (purr_entity){0};
}

static bool same(const purr_entity a, const purr_entity b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

static Hand hand(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_entity_alive(&world.entities, e) && purr_has_Hand(&world, e)) return purr_get_Hand(&world, e);
    }
    return (Hand){0};
}

static int hand_ticks(void)
{
    return hand().ticks;
}

// Whether crate `n` said it has nothing above it: no parent, its own root, and none of what a parent has
static bool at_top(const int n)
{
    const Crate c = purr_get_Crate(&world, numbered(n));
    return c.alone && !c.held && c.own && same(c.home, (purr_entity){0}) && c.beside == 0 && c.carrier == 0 && c.height == 0.0f;
}

// ...and that it is under crate `over`, with so many children at so high a place
static bool under(const int n, const int over, const int beside, const float height)
{
    const Crate c = purr_get_Crate(&world, numbered(n));
    return !c.alone && c.held && !c.own && same(c.home, numbered(over)) && c.beside == beside && c.carrier == over && c.height == height;
}

static Crate crate(const int n)
{
    return purr_get_Crate(&world, numbered(n));
}

static void to_tick(const int k)
{
    purr_world_tick(&world);
    PURR_CHECK(hand_ticks() == k);
}

// How far the drifters that nothing holds have gone, and how many went nowhere
static int gone(float *far)
{
    int still = 0;
    *far = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Drifter(&world, e)) continue;
        const float x = purr_get_Transform(&world, e).localPosition.x;
        if (x == 0.0f || x == 4.0f) still++;
        else *far += x;
    }
    return still;
}

PURR_TEST(identity_scene_top_has_nothing_above)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 4 && hand_ticks() != 1; i++) purr_world_tick(&world);
    PURR_REQUIRE(hand_ticks() == 1);

    // 1: as the scene has them. Two objects at its top have no parent both, and two roots
    PURR_CHECK(at_top(1) && at_top(2) && at_top(3));
    PURR_CHECK(!crate(1).together && crate(1).siblings && !crate(1).over);
    PURR_CHECK(under(4, 3, 2, 5.0f) && crate(4).together && !crate(4).siblings);
    PURR_CHECK(crate(3).together && crate(3).over);
    // ...and the one in a plain GameObject has something above it, which is no crate
    PURR_CHECK(!crate(7).alone && crate(7).held && !crate(7).own && !crate(7).together && !crate(7).siblings && crate(7).carrier == 0);

    // 2: what Instantiate made is the same as one at the top of the scene
    to_tick(2);
    PURR_CHECK(at_top(5) && crate(5).together && under(6, 5, 2, 0.0f));

    // 3: B under A. And the Hand's line of three was asked one a tick, of which two were at the top
    to_tick(3);
    PURR_CHECK(hand().tops == 2);
    PURR_CHECK(under(2, 1, 1, 0.0f) && crate(2).together && !crate(2).siblings && at_top(1) && crate(1).over);

    // 5: B beside C, by `SetParent(c.transform.parent)`
    to_tick(4);
    to_tick(5);
    PURR_CHECK(under(2, 3, 3, 5.0f) && !crate(2).together && at_top(1) && !crate(1).over);

    // 7: B beside A by the parent A has, which is none; F under A
    to_tick(6);
    to_tick(7);
    PURR_CHECK(at_top(2) && crate(2).siblings && !crate(2).together);
    PURR_CHECK(under(7, 1, 1, 0.0f) && crate(7).together);

    // 9: F out from under A, not back in the plain GameObject: at the top. And C's parent was changed by its GameObject
    to_tick(8);
    to_tick(9);
    PURR_CHECK(at_top(7) && !same(numbered(30), (purr_entity){0}) && crate(4).carrier == 30);

    // The one drifter that nothing holds went on by 1 each tick; under the Rig, under the Loose and in a plain
    // GameObject they went nowhere
    float far = 0;
    PURR_CHECK(gone(&far) == 3 && far == 9.0f);
    purr_world_free(&world);
}
