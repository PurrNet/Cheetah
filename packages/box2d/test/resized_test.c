// 2D shapes that go by their entity's scale while the match runs (resized.purr; box2d.purr, FollowsScale): each kind by
// the axes it goes by, one of no height or no scale back again as it was, and what stands on one that grows or goes.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "resized.h"
#include "purr_test.h"

static purr_world world, other;

static void run(purr_world *w, const int ticks)
{
    for (int i = 0; i < ticks; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static purr_entity made(purr_world *w, const int i)
{
    return *(const purr_entity *)purr_list_at(w->Resized.made, i, sizeof(purr_entity));
}

static bool near(const float a, const float b) { return fabsf(a - b) < 2e-5f * fmaxf(1, fabsf(b)); }

static bool is(const purr_float2 v, const float x, const float y)
{
    const bool same = near(v.x, x) && near(v.y, y);
    if (!same) printf("    %.9g %.9g, wanted %.9g %.9g\n", (double)v.x, (double)v.y, (double)x, (double)y);
    return same;
}

// Each as it is at a scale of x and y
static void sized(purr_world *w, const float x, const float y)
{
    const float a = fabsf(x), b = fabsf(y);
    const Box2D_Box box = purr_get_Box2D_Box(w, made(w, 0));
    PURR_CHECK(is(box.size, a, 2 * b) && is(box.offset, x, y));
    const Box2D_Circle circle = purr_get_Box2D_Circle(w, made(w, 1));
    PURR_CHECK(near(circle.radius, 0.5f * fmaxf(a, b)) && is(circle.offset, x, y));
    // Half a capsule's length is 0.75, its round ends and all
    const Box2D_Capsule up = purr_get_Box2D_Capsule(w, made(w, 2)), across = purr_get_Box2D_Capsule(w, made(w, 3));
    const float up_to = copysignf(fmaxf(0.75f * b - 0.25f * a, 0), y), across_to = copysignf(fmaxf(0.75f * a - 0.25f * b, 0), x);
    PURR_CHECK(near(up.radius, 0.25f * a) && is(up.a, 0, -up_to) && is(up.b, 0, up_to));
    PURR_CHECK(near(across.radius, 0.25f * b) && is(across.a, -across_to, 0) && is(across.b, across_to, 0));
    const Box2D_Polygon polygon = purr_get_Box2D_Polygon(w, made(w, 4));
    const purr_float2 *points = purr_list_at(polygon.points, 0, sizeof *points);
    PURR_CHECK(is(points[1], x, 0) && is(points[2], 0, y) && polygon.radius == 0.1f);
    const Box2D_Segment segment = purr_get_Box2D_Segment(w, made(w, 5));
    PURR_CHECK(is(segment.a, -x, y) && is(segment.b, x, y));
}

PURR_TEST(box2d_a_wall_code_moves_wakes_what_it_comes_against)
{
    purr_world_init(&world, 1.0f / 60.0f);
    run(&world, 98);
    PURR_CHECK(purr_get_Box2D_Body(&world, world.Resized.pushed).asleep);
    run(&world, 110);
    const float wall = purr_get_Box2D_Body(&world, world.Resized.wall).position.x, box = purr_get_Box2D_Body(&world, world.Resized.pushed).position.x;
    printf("    the wall at %.3f, the box at %.3f\n", (double)wall, (double)box);
    PURR_CHECK(fabsf(wall - 4) < 0.001f && box > wall + 0.98f);
    purr_world_free(&world);
}

static float under(purr_world *w) { return purr_get_Box2D_Body(w, w->Resized.onCrate).position.y + 50; }

PURR_TEST(box2d_a_shape_goes_by_its_entitys_scale_as_code_changes_it)
{
    purr_world_init(&world, 1.0f / 60.0f);
    run(&world, 5);
    sized(&world, 1, 1);
    PURR_CHECK(is(purr_get_Box2D_Box(&world, world.Resized.part).size, 2, 2) && is(purr_get_Box2D_Box(&world, world.Resized.part).offset, 0, 2));
    run(&world, 7);
    sized(&world, 2, -3);
    PURR_CHECK(is(purr_get_Box2D_Box(&world, world.Resized.part).size, 2, 3) && is(purr_get_Box2D_Box(&world, world.Resized.part).offset, 0, -3));
    PURR_CHECK(is(purr_get_Box2D_Box(&world, world.Resized.under).size, 3, 2));
    run(&world, 10); // The capsule up is as wide as it was and no longer than that
    sized(&world, 1, 0.001f);
    run(&world, 10);
    sized(&world, 0.001f, 0.001f);
    run(&world, 10);
    sized(&world, 1, 1);
    // ...and stays: nothing drifts
    const Box2D_Capsule back = purr_get_Box2D_Capsule(&world, made(&world, 2));
    run(&world, 10);
    const Box2D_Capsule later = purr_get_Box2D_Capsule(&world, made(&world, 2));
    PURR_CHECK(back.a.y == later.a.y && back.b.y == later.b.y && back.radius == later.radius);
    purr_world_free(&world);
}

PURR_TEST(box2d_what_stands_on_a_shape_that_grows_goes_up_and_falls_from_one_thats_gone)
{
    purr_world_init(&world, 1.0f / 60.0f);
    run(&world, 58);
    PURR_CHECK(fabsf(under(&world) - 1) < 0.02f);
    run(&world, 100);
    printf("    on a crate four times as high it's at %.4f\n", (double)under(&world));
    PURR_CHECK(fabsf(under(&world) - 2.5f) < 0.03f);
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
