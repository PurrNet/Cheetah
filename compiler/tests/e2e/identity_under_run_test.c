// Unity's searches of what is under an object and above it, for a game written in C# (compiler/csharp/tests/
// identity-under-run, whose lowered Purr this is, with its objects.tprefab for what Unity's bake writes of the tree and
// identity_under_run_scene.purr for the scene that holds the Level). Every number below is worked out by hand from
// Unity's rules: a search is of the object itself first, then depth first in Unity's order down, or each parent up,
// and leaves out what is off unless `includeInactive` is true.
//
// The tree, each Part numbered in that order: Root (1, with the Probe), A (2) with A1 (no Part; Leaf, 3, under it)
// and A2 (4), B (no Part; B1, 5, under it) and C (6). Each number the Probe keeps is the Parts found, as digits in
// the order found. Its tick k asks first and changes the tree after, so tick k sees what the ticks before it did:
//   1, 2  everything on
//   2     B turned off: from tick 3 GetComponentsInChildren<Part>() passes over B and B1, and B's own search finds none
//   3     Leaf turned off: from tick 4 Leaf's GetComponentsInParent<Part>() starts at A
//   4     every child of A destroyed in a loop (A1 with Leaf under it, and A2): from tick 5 Leaf is null
//   5     B destroyed, B1 with it, and the field set to null: from tick 6 B's searches are -1
//   6     a Twig (7) made under C: there from tick 7

#include "game.h"
#include "purr_test.h"

#include <stdio.h>

static purr_world world;

static bool probe(Probe *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Probe(&world, e)) continue;
        *out = purr_get_Probe(&world, e);
        return true;
    }
    return false;
}

PURR_TEST(identity_under_run_searches_in_unitys_order)
{
    static const struct { int first, fromA, fromB, fromBAll, every, everyAll, above, aboveAll, nearest, count; } at[] = {
        {1, 2, 5, 5, 123456, 123456, 321, 321, 1, 6},
        {1, 2, 5, 5, 123456, 123456, 321, 321, 1, 6},
        {1, 2, 0, 5, 12346, 123456, 321, 321, 1, 6},
        {1, 2, 0, 5, 1246, 123456, 21, 321, 1, 6},
        {1, 2, 0, 5, 126, 1256, -1, -1, 1, 4},
        {1, 2, -1, -1, 126, 126, -1, -1, -1, 3},
        {1, 2, -1, -1, 1267, 1267, -1, -1, -1, 4},
    };
    purr_world_init(&world, 1.0f / 30.0f);
    Probe p = {0};
    // The scene's Level makes the tree as the first tick ends: the ticks until the Probe has run once count for nothing
    for (int i = 0; i < 4 && !(probe(&p) && p.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(probe(&p) && p.ticks == 1);
    for (int k = 1; k <= (int)(sizeof at / sizeof at[0]); k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_REQUIRE(probe(&p) && p.ticks == k);
        PURR_CHECK(p.first == at[k - 1].first);
        PURR_CHECK(p.fromA == at[k - 1].fromA);
        PURR_CHECK(p.fromB == at[k - 1].fromB);
        PURR_CHECK(p.fromBAll == at[k - 1].fromBAll);
        PURR_CHECK(p.every == at[k - 1].every);
        PURR_CHECK(p.everyAll == at[k - 1].everyAll);
        PURR_CHECK(p.above == at[k - 1].above);
        PURR_CHECK(p.aboveAll == at[k - 1].aboveAll);
        PURR_CHECK(p.nearest == at[k - 1].nearest);
        PURR_CHECK(p.count == at[k - 1].count);
        if (p.every != at[k - 1].every || p.everyAll != at[k - 1].everyAll || p.above != at[k - 1].above)
            printf("    tick %d: every %d, everyAll %d, above %d, aboveAll %d, fromB %d, count %d\n", k, p.every, p.everyAll, p.above,
                   p.aboveAll, p.fromB, p.count);
    }
    purr_world_free(&world);
}
