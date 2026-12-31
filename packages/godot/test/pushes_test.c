// apply_impulse and apply_force at a place, as Godot 4.7.2 gives them: `at` counts from where the body is, and the push turns
// the body about where its weight is (pushes.purr has what Godot said of each).

#include <math.h>
#include <stdio.h>

#include "pushes.h"
#include "purr_test.h"

PURR_TEST(godot_a_push_turns_a_body_about_its_weight)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    PURR_REQUIRE(purr_list_count(w.Pushes.solid) == 5 && purr_list_count(w.Pushes.flat) == 5);
    for (int i = 0; i < 5; i++) {
        const purr_entity solid = *(const purr_entity *)purr_list_at(w.Pushes.solid, i, sizeof(purr_entity));
        const Box3D_Body b = purr_get_Box3D_Body(&w, solid);
        const Pushed3D to = purr_get_Pushed3D(&w, solid);
        const bool right = fabsf(b.velocity.x) < 1e-4f && fabsf(b.velocity.y - 1) < 1e-4f && fabsf(b.angularVelocity.x) < 1e-3f
                           && fabsf(b.angularVelocity.y) < 1e-3f && fabsf(b.angularVelocity.z - to.spins.z) < 1e-3f;
        if (!right) printf("    3D, push %d: %g up, turning %g about z, not %g\n", i, (double)b.velocity.y, (double)b.angularVelocity.z, (double)to.spins.z);
        PURR_CHECK(right);

        const purr_entity flat = *(const purr_entity *)purr_list_at(w.Pushes.flat, i, sizeof(purr_entity));
        const Box2D_Body f = purr_get_Box2D_Body(&w, flat);
        const Pushed2D goes = purr_get_Pushed2D(&w, flat);
        const bool as = fabsf(f.velocity.x) < 1e-2f && fabsf(f.velocity.y - 100) < 1e-2f && fabsf(f.spin - goes.spins) < 1e-2f;
        if (!as) printf("    2D, push %d: %g down, turning %g, not %g\n", i, (double)f.velocity.y, (double)f.spin, (double)goes.spins);
        PURR_CHECK(as);
    }
    purr_world_free(&w);
}
