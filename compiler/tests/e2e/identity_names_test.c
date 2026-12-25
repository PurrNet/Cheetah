// Unity's objects found by their names, for a game written in C# (compiler/csharp/tests/identity-names, whose lowered
// Purr this is, with its objects.tprefab for what Unity's bake writes of the objects and identity_names_scene.purr for
// the scene that holds the Level that makes them).
//
// Worked out by hand from Unity's rules. The Yard (at x 10) has the children Body (1, with a Gun under it at 0),
// Muzzle (3), Spare (4) and Beacon (5), in that order; at the top beside it are a Decoy named Pad (99) with a Base
// under it, a Base (20) with a Pad under it (1), and a DropOff (30). `transform.Find(MuzzleName)` is the Muzzle,
// `"Body/Gun"` the Gun (at 11 in the world), and `"Gun"` nothing, the Gun being no child of the Yard's;
// `GameObject.Find("Base/Pad")` passes the Decoy over for the Pad under the Base (21), `"/Base"` the Base under the
// Decoy for the one at the top (20), and `"DropOff"` is at 30. The second tick moves Spare after Beacon: from the
// third, the children go 1, 3, 5, 4 and Spare's place is 3, not 2. The third turns the Beacon off: from the fourth,
// `GameObject.Find` finds it no more, and `transform.Find` still does. Each tick, each child's Mark through `GetChild(i)`
// is the tick's times ten and its place.

#include "game.h"
#include "purr_test.h"

#include <math.h>

static purr_world world;

static bool finder(Finder *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Finder(&world, e)) continue;
        *out = purr_get_Finder(&world, e);
        return true;
    }
    return false;
}

// The Mark of the child at `x` in its parent
static int mark_at(const float x)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Mark(&world, e)) continue;
        if (fabsf(purr_get_Transform(&world, e).localPosition.x - x) < 1e-5f) return purr_get_Mark(&world, e).n;
    }
    return -1;
}

PURR_TEST(identity_names_found_as_unity_finds_them)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Finder f = {0};
    // The scene's Level is made as the first tick ends, and the objects as the next: the ticks until the Finder has run
    // once count for nothing
    for (int i = 0; i < 6 && !(finder(&f) && f.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(finder(&f) && f.ticks == 1);
    for (int t = 1; t <= 5; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(finder(&f) && f.ticks == t);
        PURR_CHECK(f.muzzleX == 3);
        PURR_CHECK(f.gunX == 11);
        PURR_CHECK(f.missing == 1);
        PURR_CHECK(f.padX == 21);
        PURR_CHECK(f.topX == 20);
        PURR_CHECK(f.dropX == 30);
        PURR_CHECK(f.beaconOn == (t <= 3 ? 1 : 0));
        PURR_CHECK(f.beaconFound == 1);
        PURR_CHECK(f.spareAt == (t <= 2 ? 2 : 3));
        PURR_CHECK(f.order == (t <= 2 ? 1345 : 1354));
        PURR_CHECK(f.turns == (t <= 2 ? 124 : 125)); // Body (1) at 0, and Spare (4) or Beacon (5) at 2
        PURR_CHECK(f.firstTwo == 13);
        PURR_CHECK(f.past == 4 + 5);
        PURR_CHECK(mark_at(1) == t * 10);
        PURR_CHECK(mark_at(4) == t * 10 + (t <= 2 ? 2 : 3));
    }
    purr_world_free(&world);
}
