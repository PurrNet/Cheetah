// Shapes that go by their entity's scale while the match runs (resized.purr; box3d.purr, FollowsScale): each kind by the
// axes it goes by, one of no scale back again as it was, and what stands on one that grows or goes.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "resized.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);

static purr_world world, other;

static void run(purr_world *w, const int ticks)
{
    for (int i = 0; i < ticks; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static void start(purr_world *w, const int ticks)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
    run(w, ticks);
}

static purr_entity made(purr_world *w, const int i)
{
    return *(const purr_entity *)purr_list_at(w->Resized.made, i, sizeof(purr_entity));
}

static bool near(const float a, const float b) { return fabsf(a - b) < 2e-5f * fmaxf(1, fabsf(b)); }

static bool is(const purr_float3 v, const float x, const float y, const float z)
{
    const bool same = near(v.x, x) && near(v.y, y) && near(v.z, z);
    if (!same) printf("    %.9g %.9g %.9g, wanted %.9g %.9g %.9g\n", (double)v.x, (double)v.y, (double)v.z, (double)x, (double)y, (double)z);
    return same;
}

// Each as it is at a scale of x, y and z, the second one's radius `own` at a scale of 1
static void sized(purr_world *w, const float x, const float y, const float z, const float own)
{
    const float a = fabsf(x), b = fabsf(y), c = fabsf(z), most = fmaxf(a, fmaxf(b, c)), least = fminf(a, fminf(b, c));
    const Box3D_Box box = purr_get_Box3D_Box(w, made(w, 0));
    PURR_CHECK(is(box.size, a, 2 * b, 3 * c) && is(box.offset, x, y, z));
    const Box3D_Sphere ball = purr_get_Box3D_Sphere(w, made(w, 1));
    PURR_CHECK(near(ball.radius, own * most) && is(ball.offset, x, 0, 0));
    PURR_CHECK(near(purr_get_Box3D_Sphere(w, made(w, 2)).radius, 0.5f * least));
    const Box3D_Capsule up = purr_get_Box3D_Capsule(w, made(w, 3)), across = purr_get_Box3D_Capsule(w, made(w, 4));
    PURR_CHECK(near(up.height, 2 * b) && near(up.radius, 0.5f * fmaxf(a, c)));
    PURR_CHECK(near(across.height, 2 * a) && near(across.radius, 0.5f * fmaxf(b, c)));
    const Box3D_Capsule person = purr_get_Box3D_Capsule(w, made(w, 5));
    PURR_CHECK(near(person.height, 2 * b) && near(person.radius, 0.5f * fmaxf(a, c)) && is(person.offset, 0, y, 0));
    PURR_CHECK(is(purr_get_Box3D_CharacterController(w, made(w, 5)).scale, x, y, z));
    // Nothing of a hull's or a mesh's is cooked again but those turned on their body
    const Box3D_HullCollider hull = purr_get_Box3D_HullCollider(w, made(w, 6)), turned = purr_get_Box3D_HullCollider(w, made(w, 7));
    PURR_CHECK(is(hull.scale, 1, 1, 1) && is(hull.offset, 0, 0.5f, 0) && is(hull.moveScale, x, y, z));
    PURR_CHECK(is((purr_float3){turned.scale.x * turned.moveScale.x, turned.scale.y * turned.moveScale.y, turned.scale.z * turned.moveScale.z}, x, y, z));
    const Box3D_MeshCollider mesh = purr_get_Box3D_MeshCollider(w, made(w, 8)), other_way = purr_get_Box3D_MeshCollider(w, made(w, 9));
    PURR_CHECK(is(mesh.scale, 1, 1, 1) && is(mesh.moveScale, x, y, z));
    PURR_CHECK(is((purr_float3){other_way.scale.x * other_way.moveScale.x, other_way.scale.y * other_way.moveScale.y, other_way.scale.z * other_way.moveScale.z}, x, y, z));
    PURR_CHECK(is(purr_get_Box3D_HeightFieldCollider(w, made(w, 10)).scale, a, b, c));
}

PURR_TEST(box3d_a_wall_code_moves_wakes_what_it_comes_against)
{
    start(&world, 98);
    PURR_CHECK(purr_get_Box3D_Body(&world, world.Resized.pushed).asleep);
    run(&world, 110);
    const float wall = purr_get_Box3D_Body(&world, world.Resized.wall).position.x, box = purr_get_Box3D_Body(&world, world.Resized.pushed).position.x;
    printf("    the wall at %.3f, the box at %.3f\n", (double)wall, (double)box);
    PURR_CHECK(fabsf(wall - 4) < 0.001f && box > wall + 0.98f);
    purr_world_free(&world);
}

static float under(purr_world *w) { return purr_get_Box3D_Body(w, w->Resized.onCrate).position.y; }

PURR_TEST(box3d_a_shape_goes_by_its_entitys_scale_as_code_changes_it)
{
    start(&world, 5);
    const Box3D_Box as_made = purr_get_Box3D_Box(&world, made(&world, 0));
    PURR_CHECK(as_made.size.x == 1 && as_made.size.y == 2 && as_made.size.z == 3 && as_made.offset.x == 1);
    sized(&world, 1, 1, 1, 0.5f);
    // Those of an object spawned at twice what they were made at
    PURR_CHECK(is(purr_get_Box3D_Box(&world, world.Resized.part).size, 2, 6, 2));
    PURR_CHECK(is(purr_get_Box3D_Box(&world, world.Resized.another).size, 2, 2, 2) && is(purr_get_Box3D_Box(&world, world.Resized.another).offset, 0, 2, 0));
    run(&world, 7);
    sized(&world, 2, 3, -4, 0.5f);
    PURR_CHECK(is(purr_get_Box3D_Box(&world, world.Resized.part).size, 2, 9, 4) &&
               is(purr_get_Box3D_Box(&world, world.Resized.part).offset, 0, 3, 0));
    PURR_CHECK(is(purr_get_Box3D_Box(&world, world.Resized.another).size, 2, 3, 4) && is(purr_get_Box3D_Box(&world, world.Resized.another).offset, 0, 3, 0));
    run(&world, 10); // The sphere's own radius is what it's at the scale it has then
    sized(&world, 0.001f, 0.001f, 0.001f, 0.25f);
    run(&world, 10);
    sized(&world, 1, 1, 1, 0.25f);
    // ...and stays: nothing drifts
    const Box3D_Box back = purr_get_Box3D_Box(&world, made(&world, 0));
    run(&world, 10);
    const Box3D_Box later = purr_get_Box3D_Box(&world, made(&world, 0));
    PURR_CHECK(back.size.x == later.size.x && back.offset.z == later.offset.z);
    purr_world_free(&world);
}

PURR_TEST(box3d_what_stands_on_a_shape_that_grows_goes_up_and_falls_from_one_thats_gone)
{
    start(&world, 58);
    PURR_CHECK(fabsf(under(&world) - 1) < 0.01f);
    run(&world, 100);
    printf("    on a crate four times as high it's at %.4f\n", (double)under(&world));
    PURR_CHECK(fabsf(under(&world) - 2.5f) < 0.02f);
    // A machine that joins has it so
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&other, bytes, size));
    free(bytes);
    for (int i = 0; i < 100; i++) {
        purr_world_tick(&world);
        purr_world_tick(&other);
        PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&world));
    }
    PURR_CHECK(under(&world) < 0);
    purr_world_free(&other);
    purr_world_free(&world);
}
