#include <math.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity THING;

static bool near(const float a, const float b)
{
    return fabsf(a - b) <= 1e-5f * fmaxf(1.0f, fabsf(b));
}

static bool eq3(const purr_float3 v, const float x, const float y, const float z)
{
    return near(v.x, x) && near(v.y, y) && near(v.z, z);
}

static bool color_is(const purr_color v, const float r, const float g, const float b, const float a)
{
    return v.r == r && v.g == g && v.b == b && v.a == a;
}

static Results results(void)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    return purr_get_Results(&world, THING);
}

PURR_TEST(math_defaults)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    const Body b = purr_get_Body(&world, THING);
    PURR_REQUIRE(purr_has_Body(&world, THING));
    PURR_CHECK(eq3(b.position, 1, 2, 3));
    PURR_CHECK(b.color.y == 0.5f && b.color.w == 1.0f);
    PURR_CHECK(b.cell.x == 3 && b.cell.y == -4);
    PURR_CHECK(b.rotation.value.w == 1.0f && b.rotation.value.x == 0.0f);
    const purr_quaternion initial_euler = purr_euler_q(purr_f3(0, PURR_PI_F / 2.0f, 0));
    PURR_CHECK(memcmp(&b.initialEuler, &initial_euler, sizeof initial_euler) == 0);
    PURR_CHECK(b.basis.c0.x == 1.0f && b.basis.c1.y == 1.0f && b.basis.c0.y == 0.0f);
    PURR_CHECK(near(b.angle, PURR_PI_F / 2.0f));
    PURR_CHECK(b.pi == PURR_PI_F);
    PURR_CHECK(color_is(b.rgbTint, 0.25f, 0.5f, 0.75f, 1));
    PURR_CHECK(color_is(b.rgbaTint, 0.25f, 0.5f, 0.75f, 0.5f));
    PURR_CHECK(color_is(b.mixedTint, 0.25f, 0.5f, 0.75f, 1));
    PURR_CHECK(color_is(b.integerTint, 1, 0, 1, 0.5f));
    PURR_CHECK(b.degreeAngle == purr_radians_f(180.0f));
    PURR_CHECK(b.degreeConstant == purr_radians_f(90.0f));
    PURR_CHECK(memcmp(&b.degreeEuler, &initial_euler, sizeof initial_euler) == 0);
}

PURR_TEST(math_constructors_and_swizzles)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    PURR_CHECK(eq3(r.swizzled, 3, 2, 1));
    PURR_CHECK(r.built.x == 1 && r.built.y == 2 && r.built.z == 7 && r.built.w == 8);
    PURR_CHECK(eq3(r.splat, 2, 2, 2));
    const Body b = purr_get_Body(&world, THING);
    PURR_CHECK(b.flat.x == 1 && b.flat.y == 3);
}

PURR_TEST(math_direction_rotation_and_scale)
{
    const Results r = results();
    const purr_float3 target = purr_normalize_f3(purr_f3(-3, 2, 1));
    PURR_CHECK(eq3(r.aimed, target.x, target.y, target.z));
    const purr_float3 opposite = purr_normalize_f3(purr_f3(-1, -2, -3));
    PURR_CHECK(eq3(r.opposite, opposite.x, opposite.y, opposite.z));
    PURR_CHECK(eq3(r.scalePoint, -2, 0, 9));
    const Body b = purr_get_Body(&world, THING);
    PURR_CHECK(eq3(purr_rotate_q(b.initialFromTo, purr_f3(1, 0, 0)), 0, 1, 0));
    PURR_CHECK(eq3(purr_transform_f4x4(b.initialScale, purr_f3(1, 1, 1)), 2, 3, 4));
}

PURR_TEST(math_operators)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    PURR_CHECK(eq3(r.scaled, 3, 5, 7));
    PURR_CHECK(r.halved.x == 3 && r.halved.y == -3 && r.halved.z == 4);
    PURR_CHECK(eq3(r.widened, 3.5f, -3.5f, 3.5f));
    PURR_CHECK(eq3(r.negated, -1, -2, -3));
}

PURR_TEST(math_color_constructors)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    PURR_CHECK(color_is(r.uvColor, 0.25f, 0.5f, 0, 1));
    PURR_CHECK(color_is(r.rgbColor, 0.25f, 0.5f, 0.75f, 1));
    PURR_CHECK(color_is(r.rgbaColor, 0.25f, 0.5f, 0.75f, 0.5f));
    PURR_CHECK(color_is(r.alphaColor, 0.25f, 0.5f, 0.75f, 0.5f));
    PURR_CHECK(color_is(r.scalarFirstColor, 0.25f, 0.5f, 0.75f, 1));
    PURR_CHECK(color_is(r.vectorMiddleColor, 0.25f, 0.5f, 0.75f, 0.5f));
    PURR_CHECK(color_is(r.pairedColor, 0.25f, 0.5f, 0.75f, 0.5f));
    PURR_CHECK(color_is(r.integerColor, 1, 0, 1, 1));
    PURR_CHECK(color_is(r.integerRgbaColor, 1, 0, 1, 0));
    PURR_CHECK(color_is(r.scalarColor, 0.25f, 0.5f, 0.75f, 0.5f));
    PURR_CHECK(color_is(r.lerpedColor, 0.25f, 0.5f, 0.75f, 0.25f));
    PURR_CHECK(color_is(r.perChannelColor, 0, 0.5f, 0.5f, 0.5f));
    PURR_CHECK(color_is(r.clampedColor, 0, 0.25f, 1, 0.75f));
    PURR_CHECK(color_is(r.saturatedColor, 0, 0.5f, 1, 1));
    PURR_CHECK(color_is(r.brighterColor, 0.25f, 0.5f, 1, 0.25f));
}

PURR_TEST(math_conversions_saturate)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    PURR_CHECK(r.truncated.x == 1 && r.truncated.y == -1 && r.truncated.z == INT32_MAX);
    PURR_CHECK(r.converted == -2);
}

PURR_TEST(math_functions)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    PURR_CHECK(r.dotted == 6.0f);
    PURR_CHECK(r.length == 13.0f);
    PURR_CHECK(eq3(r.normalized, 0, 1, 0));
    // Normalize gives zero for what has no direction, and the identity for a quaternion
    PURR_CHECK(eq3(r.stayed, 1, 2, 3));
    PURR_CHECK(r.noDirection.x == 0 && r.noDirection.y == 0);
    PURR_CHECK(r.tooShort.x == 0 && r.tooShort.y == 0 && r.tooShort.z == 0 && r.tooShort.w == 0);
    PURR_CHECK(r.noRotation.value.x == 0 && r.noRotation.value.y == 0 && r.noRotation.value.z == 0
               && r.noRotation.value.w == 1);
    PURR_CHECK(eq3(r.crossed, 0, 0, 1));
    PURR_CHECK(r.clamped == 1);
    PURR_CHECK(eq3(r.lerped, 5, 10, 15));
    PURR_CHECK(r.sine == 1.0f);
    PURR_CHECK(near(r.angle45, 45.0f));
    PURR_CHECK(r.power == 1024.0f);
}

PURR_TEST(math_quaternions_and_matrices)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    PURR_CHECK(eq3(r.rotated, 0, 0, -1));
    PURR_CHECK(eq3(r.transformed, 3, 4, 5));
    PURR_CHECK(near(r.determinant, 8.0f));
    PURR_CHECK(r.matrixFromRows.c0.x == 1 && r.matrixFromRows.c1.x == 2);
    PURR_CHECK(r.matrixFromRows.c0.y == 3 && r.matrixFromRows.c1.y == 4);
    PURR_CHECK(eq3(r.columnScaled, 0, 3, 0));
    const Body b = purr_get_Body(&world, THING);
    PURR_CHECK(near(b.rotation.value.y, sinf(PURR_PI_F / 4.0f)));
}

PURR_TEST(math_quaternion_operators_are_mul_and_rotate)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    PURR_CHECK(memcmp(&r.productOperator, &r.productCall, sizeof r.productCall) == 0);
    PURR_CHECK(memcmp(&r.productAssigned, &r.productCall, sizeof r.productCall) == 0);
    PURR_CHECK(memcmp(&r.turnedOperator, &r.turnedCall, sizeof r.turnedCall) == 0);
    PURR_CHECK(memcmp(&r.turnedInts, &r.turnedIntsCall, sizeof r.turnedIntsCall) == 0);
    // Not a component-wise product: b's rotation, then a's
    const purr_quaternion tilt = purr_euler_q(purr_f3(0.3f, -1.1f, 0.7f));
    const purr_quaternion expected = purr_mul_q(tilt, purr_get_Body(&world, THING).initialEuler);
    PURR_CHECK(memcmp(&r.productCall, &expected, sizeof expected) == 0);
}

PURR_TEST(math_swizzle_writes)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    // w = (0,0,0); w.xz = (4,5) -> (4,0,5); w.y += 1 -> (4,1,5); w.zx += (1,1) -> (5,1,6)
    PURR_CHECK(eq3(r.written, 5, 1, 6));
}

PURR_TEST(math_euler_scalar_arguments)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    PURR_CHECK(memcmp(&r.scalarEuler, &r.vectorEuler, sizeof r.scalarEuler) == 0);
    PURR_CHECK(memcmp(&r.namedEuler, &r.vectorEuler, sizeof r.namedEuler) == 0);
    PURR_CHECK(memcmp(&r.orderedEuler, &r.vectorEuler, sizeof r.orderedEuler) == 0);
    PURR_CHECK(memcmp(&r.reorderedEuler, &r.vectorEuler, sizeof r.reorderedEuler) == 0);
    const purr_quaternion integers = purr_euler_q(purr_f3(0, 180, 0));
    PURR_CHECK(memcmp(&r.integerEuler, &integers, sizeof integers) == 0);
    PURR_CHECK(r.eulerOrder == 123 && r.namedEulerOrder == 312);
}

PURR_TEST(math_degree_literals_are_exact_binary32_radians_in_float_contexts)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    const purr_float4 forms = purr_f4(purr_radians_f(180.0f), purr_radians_f(0.5f), purr_radians_f(100.0f), purr_radians_f(180.0f));
    PURR_CHECK(memcmp(&r.degreeForms, &forms, sizeof forms) == 0);
    // A decimal degree value rounds to binary32 before the multiplication,
    // just as passing that value to Math.Radians does. 2^24+1 distinguishes
    // this from multiplying its unrounded decimal value in binary64 first.
    const purr_float4 rounding = purr_f4(purr_radians_f(16777217.0f), purr_radians_f(125.0f),
        purr_radians_f(0.05f), purr_radians_f(3.4028234e38f));
    PURR_CHECK(memcmp(&r.degreeRounding, &rounding, sizeof rounding) == 0);
    const purr_float4 zeros = purr_f4(0.0f, -0.0f, 0.0f, -0.0f);
    PURR_CHECK(memcmp(&r.degreeZeros, &zeros, sizeof zeros) == 0);
    const purr_float2 subnormals = purr_f2(purr_radians_f(1e-37f), purr_radians_f(1e-40f));
    PURR_CHECK(memcmp(&r.degreeSubnormals, &subnormals, sizeof subnormals) == 0);
    PURR_CHECK(r.degreeArithmetic == -(purr_radians_f(45.0f) + purr_radians_f(90.0f)) * 2.0f);
    PURR_CHECK(r.degreeDefault == purr_radians_f(45.0f));
    PURR_CHECK(r.degreeNamed == purr_radians_f(30.0f));
    PURR_CHECK(r.degreeInferred == -purr_radians_f(180.0f));
    PURR_CHECK(r.degreeField == purr_radians_f(180.0f));
    PURR_CHECK(memcmp(&r.degreeScalarEuler, &r.degreeVectorEuler, sizeof r.degreeScalarEuler) == 0);
    PURR_CHECK(memcmp(&r.degreeNamedEuler, &r.degreeVectorEuler, sizeof r.degreeNamedEuler) == 0);
}

PURR_TEST(math_hash)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    PURR_CHECK(r.hashed == purr_hash_i(-7));
    PURR_CHECK(r.hashed2 == purr_hash_i2(purr_i2(3, -4)));
    PURR_CHECK(r.hashed3 == purr_hash_i3(purr_i3(3, -4, 9)));
    PURR_CHECK(r.hashed4 == purr_hash_i4(purr_i4(1, 2, 3, 4)));
    PURR_CHECK(r.hashed2 != r.hashed3);
}

// Noise is noise.c's, bit for bit, with 0 for a seed the call leaves out
PURR_TEST(math_noise)
{
    const Results r = results();
    PURR_REQUIRE(purr_has_Results(&world, THING));
    const purr_float2 at = purr_f2(1.0f * 0.37f + 0.11f, 2.0f * 0.37f + 0.11f);
    const purr_float3 deep = purr_f3(1.0f * 0.83f, 2.0f * 0.83f, 3.0f * 0.83f);
    PURR_CHECK(r.perlins.x == purr_perlin_f2(at, 0) && r.perlins.y == purr_perlin_f2(at, 7));
    PURR_CHECK(r.perlins.z == purr_perlin_f3(deep, 0) && r.perlins.w == purr_perlin_f3(deep, -3));
    PURR_CHECK(r.simplexes.x == purr_simplex_f2(at, 0) && r.simplexes.y == purr_simplex_f2(at, 7));
    PURR_CHECK(r.simplexes.z == purr_simplex_f3(deep, 0) && r.simplexes.w == purr_simplex_f3(deep, -3));
    const purr_float2 c2 = purr_cellular_f2(at, 0);
    const purr_float2 c3 = purr_cellular_f3(deep, 7);
    PURR_CHECK(r.cells.x == c2.x && r.cells.y == c2.y && r.cells.z == c3.x && r.cells.w == c3.y);
    PURR_CHECK(r.perlins.x != r.perlins.y && r.perlins.x != 0.0f && r.simplexes.z != r.simplexes.w);
}
