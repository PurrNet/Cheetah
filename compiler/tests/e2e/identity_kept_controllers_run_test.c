// Another object's CharacterController moved, set and read from a script that has none, in a game written in C#
// (compiler/csharp/tests/identity-kept-controllers, whose lowered Purr this is, with identity-controller's glue.purr),
// run with the Box3D package at 50 ticks a second. A walker goes at the speed the Commander gives it and lands, its
// size and settings change from there, and turned off it stays. What the Commander reads right after a Move is where it
// got to. A match set back to a snapshot has the same hashes tick by tick.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_entity walker(purr_world *w, const int lane)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Walker(w, e) && purr_get_Walker(w, e).lane == lane) return e;
    }
    return (purr_entity){0};
}

static Commander commander(purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Commander(w, e)) return purr_get_Commander(w, e);
    }
    return (Commander){0};
}

static purr_float3 at(purr_world *w, const int lane)
{
    return purr_get_Transform(w, walker(w, lane)).localPosition;
}

static bool near(const float a, const float b, const float within)
{
    return fabsf(a - b) <= within;
}

static void ticks(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static void said(purr_world *w, const char *when)
{
    for (int lane = 0; lane < 3; lane++) {
        const purr_float3 p = at(w, lane);
        printf("    %s, walker %d: (%.4f, %.4f, %.4f)\n", when, lane, (double)p.x, (double)p.y, (double)p.z);
    }
}

PURR_TEST(identity_kept_controllers_run_moved_and_set_from_another_object)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    ticks(&w, 9);
    said(&w, "tick 9");
    Commander c = commander(&w);
    const purr_float3 first = at(&w, 0);
    // Along x at 3 m/s; what was read after the Move is where the walker is, and it read its settings as they were
    PURR_CHECK(near(first.x, 9 * 0.06f, 0.07f) && near(first.x, c.at.x, 1e-5f));
    PURR_CHECK(c.slope == 45 && c.height == 2 && c.radius == 0.5f && c.on && !c.rewinds && c.found == 4 && c.missing);
    PURR_CHECK(c.tall == 2);
    // SimpleMove along z at 1 m/s, landed, and Unity's own type along -z
    PURR_CHECK(at(&w, 1).z > 4.1f && at(&w, 2).z < 8 - 0.1f);
    ticks(&w, 8);
    said(&w, "tick 17");
    c = commander(&w);
    const Box3D_CharacterController set = purr_get_Box3D_CharacterController(&w, walker(&w, 0));
    const Box3D_Capsule size = purr_get_Box3D_Capsule(&w, walker(&w, 0));
    PURR_CHECK(set.slopeLimit == 30 && near(set.stepOffset, 0.4f, 1e-5f) && size.height == 1 && size.radius == 0.25f && size.offset.y == 0.5f);
    PURR_CHECK(purr_get_Box3D_Body(&w, walker(&w, 0)).rewind && c.rewinds && c.height == 1 && c.radius == 0.25f && c.center.y == 0.5f && c.wasTall == 1);
    PURR_CHECK(c.moved && c.counted >= 1);
    // Off for two ticks, it stays; on again, it goes on
    ticks(&w, 5);
    c = commander(&w);
    const purr_float3 off = at(&w, 0);
    PURR_CHECK(!c.on && c.touched == 0);
    ticks(&w, 1);
    PURR_CHECK(at(&w, 0).x == off.x);
    ticks(&w, 20);
    said(&w, "tick 43");
    c = commander(&w);
    PURR_CHECK(c.on && at(&w, 0).x > off.x + 1);
    PURR_CHECK(!purr_get_Box3D_CharacterController(&w, walker(&w, 0)).detectCollisions);
    purr_world_free(&w);
}

// The second walker's size, set by the Fitter from its own size and from what a second name of it reads
static bool sized(purr_world *w, const char *when, const float height, const float radius, const float center)
{
    const Box3D_Capsule size = purr_get_Box3D_Capsule(w, walker(w, 1));
    printf("    %s: %.4f tall, %.4f wide, its center at %.4f\n", when, (double)size.height, (double)size.radius, (double)size.offset.y);
    return near(size.height, height, 1e-5f) && near(size.radius, radius, 1e-5f) && near(size.offset.y, center, 1e-5f);
}

PURR_TEST(identity_kept_controllers_run_sized_from_its_size)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    ticks(&w, 28);
    PURR_CHECK(sized(&w, "before", 2, 0.5f, 1));
    ticks(&w, 3);
    PURR_CHECK(sized(&w, "no shorter than wide", 1, 0.5f, 0.25f));
    ticks(&w, 2);
    PURR_CHECK(sized(&w, "its center by its height", 1.5f, 0.5f, 1.5f));
    ticks(&w, 2);
    PURR_CHECK(sized(&w, "its width by its height", 1.25f, 0.25f, 1.5f));
    ticks(&w, 2);
    PURR_CHECK(sized(&w, "shorter by a quarter", 1, 0.25f, 1.5f));
    purr_world_free(&w);
}

// What a line sets of its own controller, the next reads by the field that names it
PURR_TEST(identity_kept_controllers_run_one_controller_by_two_names)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    int seen = 0;
    for (int i = 0; i < 10; i++) {
        purr_world_tick(&w);
        for (uint32_t k = 0; k < w.entities.next_unused; k++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, k);
            if (!purr_has_Mirror(&w, e)) continue;
            const Mirror m = purr_get_Mirror(&w, e);
            if (m.slopeSet == 0) continue;
            seen++;
            if (seen <= 3) printf("    slope %g, set %g; height %g, set %g\n", (double)m.slope, (double)m.slopeSet, (double)m.height, (double)m.heightSet);
            PURR_CHECK(m.slopeSet == (m.slope == 30 ? 40.0f : 30.0f));
            PURR_CHECK(m.heightSet == (m.height == 1.5f ? 1.25f : 1.5f) && m.sum == m.heightSet * 2);
            PURR_CHECK(seen > 1 || (m.slope == 45 && m.height == 2));
        }
    }
    PURR_CHECK(seen >= 5);
    purr_world_free(&w);
}

PURR_TEST(identity_kept_controllers_run_snapshot_replay)
{
    enum { TICKS = 40 };
    static uint64_t went[TICKS];
    purr_world w = {0}, saved = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    ticks(&w, 5);
    purr_world_copy(&saved, &w);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
    }
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&saved);
        if (purr_world_hash(&saved) != went[i]) printf("    tick %d came out different\n", i + 6);
        PURR_REQUIRE(purr_world_hash(&saved) == went[i]);
    }
    purr_world_free(&saved);
    purr_world_free(&w);
}
