// `?.`, `??`, `??=` and a test against null of what names another entity without being its class, in a game written in C#
// (compiler/csharp/tests/identity-nulls-reached, whose lowered Purr this is), run with the Box3D package. The crate (4
// kilograms, at (3, 0, 0), no gravity) is pushed on by 4 newton seconds in the third tick, so it goes at 1 meter a second
// from the fourth on, 50 ticks a second; its object is turned off in the fifth, and it and the wheel are destroyed at the
// end of the sixth. What names one of them has a value until then, and is null from the seventh on.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool asked(Asker *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Asker(&world, e)) continue;
        *out = purr_get_Asker(&world, e);
        return true;
    }
    return false;
}

static bool near1(const char *what, const int tick, const float got, const float want)
{
    if (fabsf(got - want) <= 1e-4f) return true;
    printf("    %s at tick %d is %.7g, not %g\n", what, tick, got, want);
    return false;
}

static bool there(const purr_entity e)
{
    return purr_entity_alive(&world.entities, e);
}

PURR_TEST(identity_nulls_reached_run)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Asker a = {0};
    for (int i = 0; i < 4 && !(asked(&a) && a.ticks == 1); i++) purr_world_tick(&world);
    for (int t = 1; t <= 9; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(asked(&a) && a.ticks == t);
        const bool here = t <= 6; // The crate and the wheel are there until the end of the sixth
        // `crate?.mass ?? -1`, and what names nothing all along
        PURR_CHECK(near1("mass", t, a.mass, here ? 4 : -1));
        PURR_CHECK(a.lostMass == -1 && a.noSteer == -1);
        PURR_CHECK(near1("steer", t, a.steer, here ? 10 : -1));
        PURR_CHECK(a.standing == !here); // The wheel touches no ground: `wheel?.isGrounded ?? true`
        PURR_CHECK(a.heavy == here);     // `crate?.mass > 2`, which nothing is not
        PURR_CHECK(a.kept.ok == here && (!here || a.kept.value == 4));
        // At rest until the push, whose speed the tick after reads
        PURR_CHECK(a.still == (t <= 3));
        PURR_CHECK(near1("speed", t, a.speed, !here ? -1 : t <= 3 ? 0 : 1));
        // `crate?.transform.position ?? Vector3.down`, and the same through a Transform and a GameObject
        PURR_CHECK(near1("at.y", t, a.at.y, here ? 0 : -1));
        PURR_CHECK(near1("whereNot.y", t, a.whereNot.y, -1));
        PURR_CHECK(near1("where.y", t, a.where.y, here ? 0 : -1));
        if (here && t <= 3) PURR_CHECK(near1("at.x", t, a.at.x, 3) && near1("where.x", t, a.where.x, 3) && near1("whose.x", t, a.whose.x, 3));
        // `lost ?? crate` is the crate whatever became of it, as C#'s `??` gives its right side untested. `filled ??=
        // crate` and `place ??= crate?.transform` are set once
        PURR_CHECK(purr_entity_equal(a.either, a.crate) && purr_entity_equal(a.filled, a.crate));
        PURR_CHECK(purr_entity_is_null(a.lost) && purr_entity_is_null(a.nowhere) && purr_entity_is_null(a.noWheel));
        PURR_CHECK(here ? purr_entity_equal(a.place, a.crate) : purr_entity_is_null(a.place)); // (the crate's is none by then)
        PURR_CHECK(here ? purr_entity_equal(a.thing, a.crate) : there(a.thing)); // `place?.gameObject ?? gameObject`: its own
        PURR_CHECK(a.isOn == (t != 6)); // Off from the end of the fifth; after, `thing` is the Asker's own object
        // Tested against null, a Transform kept is null once its object is gone, though the field still holds it
        PURR_CHECK(a.wasSeen == (t >= 2 && here) && a.isSeen == a.wasSeen && a.noneSeen == !a.wasSeen);
        PURR_CHECK(t < 2 || purr_entity_equal(a.seen, a.crate));
        PURR_CHECK(a.madeThere == (t >= 2) && there(a.made) == (t >= 2)); // An object just spawned isn't null
        // A `?.` that gives a reference, tested
        PURR_CHECK(a.there == here && a.unset && a.chained == here);
        // The object has neither a body nor a wheel of its own
        PURR_CHECK(!a.ownBody && !a.ownWheel);
    }
    PURR_CHECK(!there(a.crate) && !there(a.wheel));
    purr_world_free(&world);
}
