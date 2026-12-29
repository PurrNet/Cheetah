// The Rigidbody of an object the code has just spawned, in a game written in Unity's C# (compiler/csharp/tests/
// identity-spawned-bodies and identity-spawned-bodies2d, whose lowered Purr this is), with the Purr each package adds to a Unity
// project: the body is kept, read, changed and pushed on the lines after its Instantiate, and is in the match with that.
// Gravity pulls the prefab, so one that is held still was held by the code. 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

#if UNITY_GLUE_3D
#define BODY(e) purr_get_Box3D_Body(&w, e)
#define HAS_BODY(e) purr_has_Box3D_Body(&w, e)
#define KINEMATIC Box3D_BodyType_Kinematic
#define TEST_NAME box3d_in_unity_a_rigidbody_is_there_right_after_its_instantiate
#define ALONG 0, 0, 5 // Vector3.forward * 5
#define IS(v, ...) near3(#v, v, __VA_ARGS__)
static bool near3(const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    if (fabsf(v.x - x) < 1e-3f && fabsf(v.y - y) < 1e-3f && fabsf(v.z - z) < 1e-3f) return true;
    printf("    %s is (%g, %g, %g), not (%g, %g, %g)\n", what, v.x, v.y, v.z, x, y, z);
    return false;
}
#else
#define BODY(e) purr_get_Box2D_Body(&w, e)
#define HAS_BODY(e) purr_has_Box2D_Body(&w, e)
#define KINEMATIC Box2D_BodyType_Kinematic
#define TEST_NAME box2d_in_unity_a_rigidbody_is_there_right_after_its_instantiate
#define ALONG 5, 0, 0 // Vector2.right * 5
#define IS(v, ...) near2(#v, v, __VA_ARGS__)
static bool near2(const char *what, const purr_float2 v, const float x, const float y, const float z)
{
    (void)z;
    if (fabsf(v.x - x) < 1e-3f && fabsf(v.y - y) < 1e-3f) return true;
    printf("    %s is (%g, %g), not (%g, %g)\n", what, v.x, v.y, x, y);
    return false;
}
#endif

static purr_world w;

static Rink rink(void)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Rink(&w, e)) return purr_get_Rink(&w, e);
    }
    return (Rink){0};
}

#define TEST(name) PURR_TEST(name)
TEST(TEST_NAME)
{
    purr_world_init(&w, 1.0f / 50.0f);
    for (int i = 0; i < 4 && rink().ticks != 1; i++) purr_world_tick(&w);
    Rink r = rink();
    PURR_REQUIRE(r.ticks == 1);

    // What the lines after each Instantiate found
    PURR_CHECK(r.weighs == 8 && IS(r.flies, 3, 1, 0) && IS(r.starts, 0, 10, 0) && IS(r.moved, 0, 20, 0));
    PURR_CHECK(r.has && !r.postHas && !r.postIs && IS(r.bladeAt, 0, 37, 0));

    // The fields keep the bodies, which are there now, with what those lines set
    PURR_REQUIRE(HAS_BODY(r.puck) && HAS_BODY(r.shot) && HAS_BODY(r.pushed) && HAS_BODY(r.blade) && HAS_BODY(r.handed));
    PURR_CHECK(BODY(r.puck).type == KINEMATIC);
    PURR_CHECK(BODY(r.named).type == KINEMATIC && BODY(r.kept).type == KINEMATIC);
    PURR_CHECK(BODY(r.shot).type != KINEMATIC && IS(BODY(r.shot).velocity, 3, 1, 0));
    PURR_CHECK(IS(BODY(r.handed).velocity, ALONG));
    // A speed and then kinematic, in that order: Unity's 3D body stops, and its 2D one goes on
    PURR_CHECK(HAS_BODY(r.stopped) && BODY(r.stopped).type == KINEMATIC);
#if UNITY_GLUE_3D
    PURR_CHECK(IS(BODY(r.stopped).velocity, 0, 0, 0) && BODY(r.stopped).mass == 4);
#else
    PURR_CHECK(IS(BODY(r.stopped).velocity, 0, 1, 0) && purr_get_Box2D_Weight(&w, r.stopped).mass == 4);
#endif
    // A field set after other lines is there for the object's own OnEarlySpawned
    PURR_CHECK(purr_get_Puck(&w, r.named).health == 50 && purr_get_Puck(&w, r.named).woke == 50);
    PURR_CHECK(purr_get_Puck(&w, r.kept).health == 60 && purr_get_Puck(&w, r.kept).woke == 60);

    // A second on: what was held is where it was put, what was shot flew on at its speed, and
    // what was pushed by 8 at 4 kilograms goes 2 meters a second
    const purr_entity shot = r.shot;
    const float shot_from = BODY(shot).position.x;
    for (int i = 0; i < 50; i++) purr_world_tick(&w);
    r = rink();
    PURR_CHECK(IS(BODY(r.puck).position, 1, 2, 3) && IS(BODY(r.puck).velocity, 0, 0, 0));
    PURR_CHECK(IS(BODY(r.named).position, 0, 50, 0) && IS(BODY(r.kept).position, 0, 60, 0));
    PURR_CHECK(fabsf(BODY(shot).position.x - shot_from - 3) < 1e-3f);
    PURR_CHECK(IS(BODY(r.shot).velocity, 3, 1, 0));
    PURR_CHECK(IS(BODY(r.pushed).velocity, 2, 0, 0));
    PURR_CHECK(IS(BODY(r.handed).velocity, ALONG));
#if UNITY_GLUE_3D
    PURR_CHECK(BODY(r.shot).mass == 8 && BODY(r.pushed).mass == 4);
#else
    PURR_CHECK(purr_get_Box2D_Weight(&w, r.shot).mass == 8 && purr_get_Box2D_Weight(&w, r.pushed).mass == 4);
#endif
    // A coroutine's object once it has waited: what it was made with, and changed as any other is
    PURR_CHECK(r.waited == 80 && r.still && r.read == 75);
    purr_world_free(&w);
}
