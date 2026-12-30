// Shapes sized again at the scale their entity is spawned at (scaled.purr; box3d.purr, MadeAt): each kind by the axes it
// goes by, one spawned at the scale it was made at to the bit, a hull and a mesh as what lands on them finds them, and
// wheels that keep what they were sized by as the body on them sleeps.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "scaled.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);

static void start(purr_world *w, const int ticks)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
    for (int i = 0; i < ticks; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static purr_entity made(purr_world *w, const int i)
{
    return *(const purr_entity *)purr_list_at(w->Scaled.made, i, sizeof(purr_entity));
}

static bool near(const float a, const float b) { return fabsf(a - b) < 1e-5f; }

static bool is(const purr_float3 v, const float x, const float y, const float z)
{
    return near(v.x, x) && near(v.y, y) && near(v.z, z);
}

PURR_TEST(box3d_a_shape_is_sized_by_the_scale_its_spawned_at)
{
    static purr_world w;
    start(&w, 1);
    const Box3D_Box box = purr_get_Box3D_Box(&w, made(&w, 0));
    PURR_CHECK(is(box.size, 2, 6, 12) && is(box.offset, 2, 3, -4));
    const Box3D_Box as_made = purr_get_Box3D_Box(&w, made(&w, 1));
    PURR_CHECK(as_made.size.x == 0.1f && as_made.size.y == 0.2f && as_made.size.z == 0.3f);
    PURR_CHECK(as_made.offset.x == 0.7f && as_made.offset.y == 0.9f && as_made.offset.z == 1.3f);
    const Box3D_Box less = purr_get_Box3D_Box(&w, made(&w, 2));
    PURR_CHECK(is(less.size, 1, 2, 3) && is(less.offset, 1, 1, 1));
    PURR_CHECK(is(purr_get_Box3D_Box(&w, made(&w, 3)).size, 1, 2, 3)); // Nothing says what it was made at
    const Box3D_Sphere sphere = purr_get_Box3D_Sphere(&w, made(&w, 4));
    PURR_CHECK(near(sphere.radius, 2) && is(sphere.offset, 2, 0, 0));
    const Box3D_Capsule up = purr_get_Box3D_Capsule(&w, made(&w, 5)), across = purr_get_Box3D_Capsule(&w, made(&w, 6));
    PURR_CHECK(near(up.height, 6) && near(up.radius, 2));
    PURR_CHECK(near(across.height, 4) && near(across.radius, 2));
    const Box3D_Capsule character = purr_get_Box3D_Capsule(&w, made(&w, 7));
    PURR_CHECK(near(character.height, 6) && near(character.radius, 2) && is(character.offset, 0, 3, 0));
    PURR_CHECK(is(purr_get_Box3D_CharacterController(&w, made(&w, 7)).scale, 2, 3, 4));
    const Box3D_Wheel wheel = purr_get_Box3D_Wheel(&w, made(&w, 8));
    PURR_CHECK(near(wheel.radius, 1.5f) && near(wheel.suspensionDistance, 0.75f) && near(wheel.forceAppPointDistance, 1.5f));
    PURR_CHECK(is(wheel.center, 2, 3, 4));
    const Box3D_Wheel sized = purr_get_Box3D_Wheel(&w, w.Scaled.wheel);
    PURR_CHECK(near(w.Scaled.wheelSeen, 1.5f) && near(sized.radius, 0.7f) && near(sized.suspensionDistance, 0.75f));
    PURR_CHECK(is(purr_get_Box3D_HullCollider(&w, made(&w, 9)).scale, 2, 2, 2));
    PURR_CHECK(is(purr_get_Box3D_HullCollider(&w, made(&w, 9)).offset, 0, 1, 0));
    PURR_CHECK(is(purr_get_Box3D_MeshCollider(&w, made(&w, 10)).scale, 3, 3, 3));
    // Under one of twice the scale
    const Box3D_Box held = purr_get_Box3D_Box(&w, w.Scaled.part);
    printf("    under one of twice the scale: %.9g %.9g %.9g at %.9g %.9g %.9g\n", (double)held.size.x, (double)held.size.y, (double)held.size.z,
           (double)held.offset.x, (double)held.offset.y, (double)held.offset.z);
    PURR_CHECK(is(held.size, 2, 2, 2) && is(held.offset, 2, 2, 2));
    purr_world_free(&w);
}

PURR_TEST(box3d_what_lands_on_a_hull_or_a_mesh_spawned_larger_finds_it_so)
{
    static purr_world w;
    start(&w, 120);
    const float on_hull = purr_get_Box3D_Body(&w, w.Scaled.onHull).position.y, on_mesh = purr_get_Box3D_Body(&w, w.Scaled.onMesh).position.y;
    printf("    after 120 ticks the box on the hull is at %.3f, the one on the mesh at %.3f\n", (double)on_hull, (double)on_mesh);
    PURR_CHECK(fabsf(on_hull - 2.25f) < 0.02f);
    PURR_CHECK(fabsf(on_mesh - 0.25f) < 0.02f);
    purr_world_free(&w);
}

static void check_cart_wheels(purr_world *w)
{
    const purr_entity on[2] = {w->Scaled.cart, w->Scaled.cartWheel};
    for (int i = 0; i < 2; i++) {
        const Box3D_Wheel wheel = purr_get_Box3D_Wheel(w, on[i]);
        PURR_CHECK(near(wheel.radius, 0.4f) && wheel.madeAtX == 2 && wheel.madeAtY == 2 && wheel.madeAtZ == 2);
        PURR_CHECK(wheel.grounded && wheel.spin == 0);
    }
}

// A wheel here is longer than in a game where nothing is sized by a scale: C reads the whole of one whose body sleeps,
// and the whole of one that code puts to sleep, which it writes back too
PURR_TEST(box3d_a_body_sleeps_on_wheels_sized_by_a_scale)
{
    static purr_world w;
    start(&w, 300);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Scaled.cart).asleep);
    check_cart_wheels(&w);
    Box3D_Body body = purr_get_Box3D_Body(&w, w.Scaled.cart);
    body.asleep = false;
    body.velocity.z = 1;
    purr_set_Box3D_Body(&w, w.Scaled.cart, body);
    for (int i = 0; i < 5; i++) purr_world_tick(&w);
    body = purr_get_Box3D_Body(&w, w.Scaled.cart);
    PURR_CHECK(!body.asleep && body.velocity.z > 0.1f);
    body.asleep = true;
    purr_set_Box3D_Body(&w, w.Scaled.cart, body);
    for (int i = 0; i < 10; i++) purr_world_tick(&w);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Scaled.cart).asleep);
    check_cart_wheels(&w);
    purr_world_free(&w);
}
