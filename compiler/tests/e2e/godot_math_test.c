// A Godot C# game's Mathf and vector methods, run in a match (compiler/csharp/tests-godot/math): each answer is Godot's.
// Where C#'s own differ from GDScript's, they're C#'s: Mathf.Round takes a half to the even number, as .NET does

#include <stdbool.h>
#include <stdio.h>

#include "game.h"
#include "purr/math.h"
#include "purr_test.h"

static purr_world w;

static bool is(const char *what, const float got, const float want)
{
    const bool right = purr_abs_f(got - want) < 0.0001f;
    if (!right) printf("    %s is %g, and Godot's %g\n", what, (double)got, (double)want);
    return right;
}

static bool is2(const char *what, const purr_float2 got, const float x, const float y)
{
    const bool one = is(what, got.x, x), two = is(what, got.y, y);
    return one && two;
}

static bool is3(const char *what, const purr_float3 got, const float x, const float y, const float z)
{
    const bool one = is(what, got.x, x), two = is(what, got.y, y), three = is(what, got.z, z);
    return one && two && three;
}

PURR_TEST(godot_csharp_math_is_godots)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    const Sums s = w.Sums;
    PURR_CHECK(is("Round(2.5)", s.round, 2.0f));
    PURR_CHECK(is("Round(-2.5)", s.roundDown, -2.0f));
    PURR_CHECK(s.roundToInt == 2);
    PURR_CHECK(is("LerpAngle(3, -3, 0.5)", s.lerpAngle, 3.14159265f));
    PURR_CHECK(is("LerpAngle(0, 1, 2)", s.lerpAngleFar, 2.0f));
    PURR_CHECK(is("InverseLerp(0, 2, 5)", s.inverseLerp, 2.5f));
    PURR_CHECK(is("Remap(5, 0, 2, 10, 20)", s.remap, 35.0f));
    PURR_CHECK(is("Wrap(2.5, -1, 1)", s.wrap, 0.5f));
    PURR_CHECK(is("Wrap(-2.5, 0, 1)", s.wrapBack, 0.5f));
    PURR_CHECK(s.wrapInt == 4);
    PURR_CHECK(s.near);
    PURR_CHECK(!s.apart);
    PURR_CHECK(s.zero);
    PURR_CHECK(is("DistanceSquaredTo(a - b)", s.farSquared, 85.0f));
    PURR_CHECK(is("Cross(a - b)", s.turn, -3.0f));
    PURR_CHECK(is3("GetEuler", s.euler, 0.3f, -2.0f, 0.4f));
    PURR_CHECK(is("signed gate roll", s.gateRoll, -1.35f));
    PURR_CHECK(is("AngleDifference(3, -3)", s.difference, 0.2831853f));
    PURR_CHECK(is("RotateToward(3, -3, 0.1)", s.toward, 3.1f));
    PURR_CHECK(is("PosMod(-2.5, 2)", s.posMod, 1.5f));
    PURR_CHECK(s.posModInt == 2);
    // GD.RandRange(int, int) includes both ends, at int's top and bottom too, either way round
    PURR_CHECK(s.top > 0 && s.belowTop > 0 && s.top + s.belowTop == 64);
    PURR_CHECK(s.bottom > 0 && s.aboveBottom > 0 && s.bottom + s.aboveBottom == 64);
    PURR_CHECK(s.swappedLow > 0 && s.swappedHigh > 0 && s.swappedOut == 0);
    PURR_CHECK(s.wholeNegative > 16 && s.wholePositive > 16 && s.wholeNegative + s.wholePositive == 64);
    PURR_CHECK(is("Snapped(2.7, 0.5)", s.snapped, 2.5f));
    PURR_CHECK(is("PingPong(2.5, 2)", s.pingPong, 1.5f));
    PURR_CHECK(is2("DirectionTo", s.direction, 0.707107f, 0.707107f));
    PURR_CHECK(is2("LimitLength", s.limited, 1.5f, 2.0f));
    PURR_CHECK(is2("Slide", s.slid, 3.0f, 0.0f));
    PURR_CHECK(is2("Reflect", s.mirrored, -3.0f, 4.0f));
    PURR_CHECK(is2("Project", s.projected, 3.0f, 0.0f));
    PURR_CHECK(is2("Round", s.rounded, 2.0f, 2.0f));
    PURR_CHECK(is2("Orthogonal", s.across, 4.0f, -3.0f));
    PURR_CHECK(is("AngleTo", s.angleTo, -0.6435011f));
    PURR_CHECK(is("AngleToPoint", s.angleToPoint, 0.7853982f));
    PURR_CHECK(is3("DirectionTo", s.direction3, 0.285714f, 0.428571f, 0.857143f));
    PURR_CHECK(is3("LimitLength", s.limited3, 1.0f, 1.5f, 3.0f));
    PURR_CHECK(is3("Slide", s.slid3, 2.0f, 0.0f, 6.0f));
    PURR_CHECK(is3("Snapped", s.snapped3, 2.25f, 4.0f, 8.0f));
    PURR_CHECK(is3("Rotated", s.turned3, 1.988546f, 3.0f, -6.003806f));
    PURR_CHECK(is("AngleTo", s.angleTo3, 1.1278853f));
    PURR_CHECK(is("SignedAngleTo", s.signed3, -1.2810446f));
    // A vector's hash is Math.Hash's, where GodotSharp's is another each time the game starts; 0 and -0 are one
    PURR_CHECK(s.hashCell == purr_hash_i3((purr_int3){1, 2, 3}));
    PURR_CHECK(s.hashAt == purr_hash_f3((purr_float3){2, 4, 6}));
    PURR_CHECK(s.hashZero == purr_hash_f3((purr_float3){0, 0, 0}) && s.hashNegative == s.hashZero);
    PURR_CHECK(s.hashGd == purr_hash_i2((purr_int2){4, 5}));
    PURR_CHECK(s.hashTurn == purr_hash_f4((purr_float4){0, 0, 0, 1}));
    PURR_CHECK(s.hashTint == purr_hash_f4((purr_float4){1, 0.5f, 0.25f, 1}));
    PURR_CHECK(s.hashNumber == 0x40200000); // .NET's own of a float: its bits
    purr_world_free(&w);
}
