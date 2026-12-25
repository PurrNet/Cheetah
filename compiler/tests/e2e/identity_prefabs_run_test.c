// What `Instantiate` makes from a prefab a field holds, for a game written in C# (compiler/csharp/tests/
// identity-prefabs-run, whose lowered Purr this is, with its objects.tprefab for what Unity's bake writes of the
// prefabs and identity_prefabs_run_scene.purr for the scene that holds the Nest). Every number below is worked out by
// hand from the C#.
//
// The prefabs: Wolf, an Enemy of health 20 at the origin; Bear, an Enemy of health 80 at x = 1; Box, a Crate of
// weight 5. The Nest, at x = 4, has the Spawner and the Probe. The Probe counts before the Spawner acts, and what a
// tick makes is there from the next, so tick k's counts are of what the Spawner's ticks before k made:
//   1  a Wolf as its prefab has it
//   2  a Wolf at (1, 2, 3) with health 50 and rank 2 set over the prefab's, kept in `last`
//   3  a Wolf under the Nest (the prefab's own place is its place under it: x = 4 in the world), rank 3, led by `last`
//   4  a Wolf and a Bear from the list, and two Bears from the struct's field, ranks 40 and 41
//   5  a Box at x = 9 from the GameObject's field, and a Box whose weight is set to 7
//   6  nothing: the field the Inspector left empty is null
//   7  `last` destroyed, so the Wolf it led is led by nothing
//   8  a Box whose weight is 9 and a Wolf of rank 9, each made and set in one line
//   9  a Box to be destroyed a tenth of a second on and a Wolf of rank 100 two tenths on: at thirty ticks a second
//      three ticks and six. Both are there from tick 10; what waits goes on at the end of the third tick after the
//      one that asked (12), so tick 13 counts no such Box, and the Wolf's wait ends with tick 15

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool probe(Probe *out, Spawner *spawner)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Probe(&world, e)) continue;
        *out = purr_get_Probe(&world, e);
        *spawner = purr_get_Spawner(&world, e);
        return true;
    }
    return false;
}

PURR_TEST(identity_prefabs_run_instantiate_makes_what_the_field_holds)
{
    // What the Probe counts at each of its ticks
    static const struct { int enemies, health, ranks, led, under; float x; int crates, weight; } at[] = {
        {0, 0, 0, 0, 0, 0, 0, 0},
        {1, 20, 0, 0, 0, 0, 0, 0},
        {2, 70, 2, 0, 0, 1, 0, 0},
        {3, 90, 5, 1, 1, 5, 0, 0},
        {7, 350, 86, 1, 1, 8, 0, 0},
        {7, 350, 86, 1, 1, 8, 2, 12},
        {7, 350, 86, 1, 1, 8, 2, 12},
        {6, 300, 84, 0, 1, 7, 2, 12},
        {7, 320, 93, 0, 1, 7, 3, 21},
        {8, 340, 193, 0, 1, 7, 4, 26},
        {8, 340, 193, 0, 1, 7, 4, 26},
        {8, 340, 193, 0, 1, 7, 4, 26},
        {8, 340, 193, 0, 1, 7, 3, 21},
        {8, 340, 193, 0, 1, 7, 3, 21},
        {8, 340, 193, 0, 1, 7, 3, 21},
        {7, 320, 93, 0, 1, 7, 3, 21},
    };
    purr_world_init(&world, 1.0f / 30.0f);
    Probe p = {0};
    Spawner s = {0};
    // The scene's Nest is made in the first tick: the ticks until the Probe has run once count for nothing
    for (int i = 0; i < 4 && !(probe(&p, &s) && p.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(probe(&p, &s) && p.ticks == 1);
    for (int k = 1; k <= (int)(sizeof at / sizeof at[0]); k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_REQUIRE(probe(&p, &s) && p.ticks == k && s.ticks == k);
        PURR_CHECK(p.enemies == at[k - 1].enemies);
        PURR_CHECK(p.health == at[k - 1].health);
        PURR_CHECK(p.ranks == at[k - 1].ranks);
        PURR_CHECK(p.led == at[k - 1].led);
        PURR_CHECK(p.under == at[k - 1].under);
        PURR_CHECK(p.x == at[k - 1].x);
        PURR_CHECK(p.crates == at[k - 1].crates);
        PURR_CHECK(p.weight == at[k - 1].weight);
        // The empty field made nothing, and the code went the way of null
        PURR_CHECK(s.skipped == (k >= 6 ? 1 : 0));
        // Each Enemy's Awake and Start kept its rank and one: an object is made with the rank the lines after its
        // Instantiate set, so its Awake, run as the tick ends, has read that rank (in Unity, the prefab's 0)
        PURR_CHECK(p.woke == p.ranks + p.enemies);
        PURR_CHECK(p.started == p.ranks + p.enemies);
        // ...and what its Awake set is kept over the maker's: every Enemy's tier is 1, the one made with 7 too
        PURR_CHECK(p.tiers == p.enemies);
    }
    purr_world_free(&world);
}
