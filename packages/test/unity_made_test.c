// Bodies the code that spawned them looks at at once, in a Unity project's game (each package's test/unity_made.purr, with the
// Purr its unity.json adds): each is where its Transform has it from the first look on, and one code puts somewhere before
// its first step starts there, with its Transform.

#include <math.h>
#include <string.h>

#include "unity_made.h"
#include "purr_test.h"

#if UNITY_GLUE_3D
#define GET purr_get_Box3D_Body
#define IS(at, x2, y2, x3, y3, z3) near3(at, x3, y3, z3)
#define TEST_NAME box3d_in_unity_a_body_is_there_for_the_code_that_spawned_it
static bool near3(const purr_float3 at, const float x, const float y, const float z)
{
    return fabsf(at.x - x) < 1e-3f && fabsf(at.y - y) < 1e-3f && fabsf(at.z - z) < 1e-3f;
}
#else
#define UNITY_GLUE_3D 0
#define GET purr_get_Box2D_Body
#define IS(at, x2, y2, x3, y3, z3) near2(at, x2, y2)
#define TEST_NAME box2d_in_unity_a_body_is_there_for_the_code_that_spawned_it
static bool near2(const purr_float2 at, const float x, const float y)
{
    return fabsf(at.x - x) < 1e-3f && fabsf(at.y - y) < 1e-3f;
}
#endif

static bool shown(const purr_world *w, const purr_entity e, const float x, const float y)
{
    const purr_float3 at = purr_get_Transform(w, e).localPosition;
    return fabsf(at.x - x) < 1e-3f && fabsf(at.y - y) < 1e-3f;
}

#define TEST(name) PURR_TEST(name)
TEST(TEST_NAME)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    Maker m = purr_get_Maker(&w, w.Board.maker);
    PURR_REQUIRE(m.step == 1);
    // As it was looked at
    PURR_CHECK(IS(m.seen, 1, 2, 1, 2, 3));
#if UNITY_GLUE_3D
    PURR_CHECK(fabsf(m.turned.value.y - sqrtf(0.5f)) < 1e-5f && fabsf(m.turned.value.w - sqrtf(0.5f)) < 1e-5f);
#else
    PURR_CHECK(fabsf(m.turned - 1) < 1e-5f);
#endif
    PURR_CHECK(IS(m.blade, 1 + 4 * cosf(1), 2 + 4 * sinf(1), 5, 2, 3)); // Under it, turned with it
    PURR_CHECK(IS(m.follows, 1, 20, 1, 2, 30));
    PURR_CHECK(IS(m.homeSeen, 0, 0, 0, 0, 0));
    PURR_CHECK(IS(m.underSeen, 11, 50, 11, 50, 0)); // By the maker's Transform as it had just made it
    // ...and as it's there
    PURR_CHECK(IS(GET(&w, m.puck).position, 1, 20, 1, 2, 30));
    PURR_CHECK(IS(GET(&w, m.put).position, 4, 51, 4, 5, 7));
    PURR_CHECK(IS(GET(&w, m.home).position, 0, 0, 0, 0, 0));
    PURR_CHECK(IS(GET(&w, m.under).position, 11, 50, 11, 50, 0) && IS(purr_get_Starts(&w, m.under).at, 11, 50, 11, 50, 0));
    PURR_CHECK(IS(GET(&w, m.left).position, -30, 0, -30, 0, 0));
    // The step starts each there, and its Transform goes to where code put the body
    purr_world_tick(&w);
    m = purr_get_Maker(&w, w.Board.maker);
    PURR_CHECK(GET(&w, m.put).id != 0 && IS(GET(&w, m.put).position, 4, 51, 4, 5, 7) && shown(&w, m.put, 4, UNITY_GLUE_3D ? 5 : 51));
    PURR_CHECK(IS(GET(&w, m.home).position, 0, 0, 0, 0, 0) && shown(&w, m.home, 0, 0));
    PURR_CHECK(IS(GET(&w, m.under).position, 11, 50, 11, 50, 0) && shown(&w, m.under, 1, 0));
    PURR_CHECK(IS(GET(&w, m.left).position, -30, 0, -30, 0, 0));
    // One put somewhere by its own code as it starts, before its first step
    PURR_CHECK(IS(GET(&w, w.Board.self).position, 7, 80, 7, 8, 9) && shown(&w, w.Board.self, 7, UNITY_GLUE_3D ? 8 : 80));
    for (int i = 0; i < 59; i++) purr_world_tick(&w);
    PURR_CHECK(IS(GET(&w, m.pushed).position, 0, -37, 3, 0, -40)); // Three meters the way it faces, in a second
    purr_world_free(&w);
}
