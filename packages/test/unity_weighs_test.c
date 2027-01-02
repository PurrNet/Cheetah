// A lopsided body of a Unity project's game in the tick it's made in (box3d/test/unity_weighs.purr, box2d's): code reads
// where its weight is, its children's colliders with it, and it goes as fast as code said. The center read as nothing once.

#include <math.h>
#include <stdio.h>

#include "unity_weighs.h"
#include "purr_test.h"

#if UNITY_GLUE_3D
typedef Box3D_Body BODY;
#define BODY_GET purr_get_Box3D_Body
#define NAME box3d_in_unity_a_center_counts_what_children_weigh_at_once
#else
typedef Box2D_Body BODY;
#define BODY_GET purr_get_Box2D_Body
#define NAME box2d_in_unity_a_center_counts_what_children_weigh_at_once
#endif
#define NAMED_TEST(name) PURR_TEST(name) // NAME expanded first

static purr_world world;

NAMED_TEST(NAME)
{
    purr_world_init(&world, 1.0f / 60.0f);
    int seen = 0;
    for (int tick = 0; tick < 4; tick++) {
        purr_world_tick(&world);
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (!purr_entity_alive(&world.entities, e) || !purr_has_Weighed(&world, e)) continue;
            seen++;
            const Weighed w = purr_get_Weighed(&world, e);
            const BODY b = BODY_GET(&world, e);
            // A box of 2 on it, one of 2 two to its right, and one of 4 two above that
            PURR_CHECK(fabsf(w.first.x - 1.5f) < 1e-6f && fabsf(w.first.y - 1.0f) < 1e-6f);
            if (w.age >= 2) PURR_CHECK(fabsf(w.then.x - w.first.x) < 1e-6f && fabsf(w.then.y - w.first.y) < 1e-6f);
            PURR_CHECK(fabsf(b.velocity.x - 1.0f) < 1e-6f && fabsf(b.velocity.y - 2.0f) < 1e-6f);
        }
    }
    PURR_CHECK(seen == 4);
    purr_world_free(&world);
}
