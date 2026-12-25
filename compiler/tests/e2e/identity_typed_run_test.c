// What holds through a reference that says its class, for a game written in C# (compiler/csharp/tests/
// identity-typed-run, whose lowered Purr this is): `public Enemy target;` is an `Entity<Enemy>`, through which an
// entity that has no Enemy is no entity. Every number below is worked out by hand from the C#.
//
// The scene: `real`, an Enemy (health 9) with a Body (mass 10); `fake`, a Body (mass 20) and no Enemy, which the
// Probe holds as an Enemy (C# has null for it) and as a GameObject; `gone`, an Enemy (health 7) with a Body (mass
// 30) that stops being an Enemy at the end of its third tick. Each tick the Probe reads the three, then adds 1 to
// each one's mass through its reference. At its sixth tick it destroys `fake` and `gone` through their references,
// at its eighth `real` through its reference and `fake` as a GameObject.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool probe(Probe *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Probe(&world, e)) continue;
        *out = purr_get_Probe(&world, e);
        return true;
    }
    return false;
}

// How many entities have a Body, and whether one has this mass
static int bodies(const int32_t mass, bool *found)
{
    int count = 0;
    *found = false;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Body(&world, e)) continue;
        count++;
        if (purr_get_Body(&world, e).mass == mass) *found = true;
    }
    return count;
}

PURR_TEST(identity_typed_run_an_entity_without_the_class_is_no_entity_through_the_reference)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Probe p = {0};
    // The scene's entities are made in the first tick: the ticks until the Probe has run once count for nothing
    for (int i = 0; i < 4 && !(probe(&p) && p.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(probe(&p) && p.ticks == 1);
    bool found = false;
    for (int k = 1; k <= 10; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_CHECK(probe(&p) && p.ticks == k);
        // An Enemy, read and changed through its reference, until it is destroyed through it (the eighth tick)
        if (k <= 8) {
            PURR_CHECK(p.isReal == 1 && p.health == 9 && p.mass == 10 + (k - 1));
        } else {
            PURR_CHECK(p.isReal == 0 && p.health == 0 && p.mass == 0);
        }
        // An entity that never was an Enemy: nothing is read through the reference, its Body neither, and nothing
        // is changed. The GameObject reads whatever is there: the Body's mass, still 20
        PURR_CHECK(p.isFake == 0 && p.fakeHealth == 0 && p.fakeMass == 0);
        PURR_CHECK(p.whateverMass == (k <= 8 ? 20 : 0));
        // An Enemy that stops being one after its third tick: read and changed until then, nothing after
        if (k <= 3) {
            PURR_CHECK(p.isGone == 1 && p.goneHealth == 7 && p.goneMass == 30 + (k - 1));
        } else {
            PURR_CHECK(p.isGone == 0 && p.goneHealth == 0 && p.goneMass == 0);
        }
        // The Bodies that are there after the tick. The one that stopped being an Enemy keeps the mass its last
        // change through the reference left (33) and is not destroyed through it (the sixth tick); the one that
        // never was an Enemy keeps its 20 and is destroyed as a GameObject, with the Enemy (the eighth)
        const int count = bodies(33, &found);
        PURR_CHECK(count == (k < 8 ? 3 : 1));
        PURR_CHECK(found == (k >= 3));
        bodies(20, &found);
        PURR_CHECK(found == (k < 8));
        bodies(10 + k, &found);
        PURR_CHECK(found == (k < 8));
    }
    purr_world_free(&world);
}
