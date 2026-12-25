// Unity's math as the C# front end lowers it (compiler/csharp/tests/identity-math, whose expected Purr this game is),
// run: a search that starts from infinity, a limit that is none, SmoothDamp in each kind and form, the rolls inside
// a circle and a sphere, a rect from its corners, and a rotation's angles read and set. What Unity itself gives for
// the same inputs is in identity_math_unity.h, and the helpers are held against it: SmoothDamp and MinMaxRect bit
// for bit, the angles within what two libraries' asin and atan2 differ by. A tick is a sixtieth of a second.
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "identity_math_unity.h"
#include "purr_test.h"

#define ROWS(table) ((int)(sizeof(table) / sizeof(table[0])))

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns: three marks, the scout, the
// follower and the turret.
static purr_entity NEAR_MARK, SCOUT, FOLLOWER, TURRET;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    NEAR_MARK = purr_entity_in_slot(&world.entities, 2);
    SCOUT = purr_entity_in_slot(&world.entities, 4);
    FOLLOWER = purr_entity_in_slot(&world.entities, 5);
    TURRET = purr_entity_in_slot(&world.entities, 6);
}

static float number(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static uint32_t bits(float value)
{
    uint32_t b;
    memcpy(&b, &value, sizeof b);
    return b;
}

#define INFINITE 0x7f800000u
#define SIXTIETH 0x3c888889u

// The simulation is given no infinity: Unity's `Mathf.Infinity` is the largest float in what the C# lowers to, and
// what Unity gave with infinity is what the helper must give with that.
static float limit(uint32_t b)
{
    return b == INFINITE ? FLT_MAX : number(b);
}

// `float shortestDistance = Mathf.Infinity;` then `if (distance < shortestDistance)`: the first mark in reach is
// nearer than the start, and with none in reach the start is still there for `==` to find.
PURR_TEST(identity_math_a_search_starts_from_the_largest_float)
{
    start();
    PURR_REQUIRE(purr_has_Scout(&world, SCOUT) && purr_has_Follower(&world, FOLLOWER) && purr_has_Turret(&world, TURRET));
    purr_world_tick(&world);
    Scout scout = purr_get_Scout(&world, SCOUT);
    // The marks are 5, the root of 2 and 10 away, worth 2, 5 and 3; the scout reaches 2
    PURR_CHECK(purr_entity_equal(scout.nearest, NEAR_MARK) && !scout.none);
    PURR_CHECK(scout.nearestDistance > 1.4142f && scout.nearestDistance < 1.4143f);
    // From negative infinity up, and by `-Mathf.Infinity`; from `-Mathf.NegativeInfinity` down
    PURR_CHECK(scout.farthest == 10.0f && purr_entity_equal(scout.richest, NEAR_MARK) && scout.least == 2.0f);
    // No mark in reach: nothing found, the start still there, and what was found before left as it was
    scout.reach = 1.0f;
    PURR_REQUIRE(purr_set_Scout(&world, SCOUT, scout));
    purr_world_tick(&world);
    scout = purr_get_Scout(&world, SCOUT);
    PURR_CHECK(scout.none && purr_entity_equal(scout.nearest, (purr_entity){0}));
    PURR_CHECK(scout.nearestDistance > 1.4142f && scout.nearestDistance < 1.4143f);
    // `Mathf.Min(shortest, distance)` from positive infinity is the least distance, here past the reach
    PURR_CHECK(scout.least == 2.5f && scout.farthest == 10.0f);
    // `Mathf.Max(reach, Mathf.NegativeInfinity)` is the reach
    PURR_CHECK(scout.reach == 1.0f);
    purr_world_free(&world);
}

// `Mathf.Clamp(countdown, 0f, Mathf.Infinity)`: clamped below, and never above.
PURR_TEST(identity_math_a_limit_that_is_none_limits_nothing)
{
    start();
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Scout(&world, SCOUT).countdown > 0.033f && purr_get_Scout(&world, SCOUT).countdown < 0.034f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world); // (Its warnings are logged on the way: ticks 2 to 5)
    PURR_CHECK(purr_get_Scout(&world, SCOUT).countdown == 0.0f);
    Scout scout = purr_get_Scout(&world, SCOUT);
    scout.countdown = 3.0e38f;
    PURR_REQUIRE(purr_set_Scout(&world, SCOUT, scout));
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Scout(&world, SCOUT).countdown == 3.0e38f);
    purr_world_free(&world);
}

// `Random.insideUnitCircle` and `Random.insideUnitSphere`: every point inside, and spread evenly over the area and
// the volume, whose mean distances from the middle are two thirds and three quarters of the radius (a point as
// likely at any distance would average a half).
PURR_TEST(identity_math_rolls_inside_a_circle_and_a_sphere)
{
    start();
    double flat = 0, round = 0;
    float furthest_flat = 0, furthest_round = 0;
    bool moved = false;
    purr_float2 before = {0};
    const int ROLLS = 4000;
    for (int i = 0; i < ROLLS; i++) {
        purr_world_tick(&world);
        const Scout scout = purr_get_Scout(&world, SCOUT);
        const float a = sqrtf(scout.spot.x * scout.spot.x + scout.spot.y * scout.spot.y) / 3.0f; // `insideUnitCircle * 3f`
        const float b = sqrtf(scout.inside.x * scout.inside.x + scout.inside.y * scout.inside.y + scout.inside.z * scout.inside.z);
        flat += a;
        round += b;
        if (a > furthest_flat) furthest_flat = a;
        if (b > furthest_round) furthest_round = b;
        if (i > 0 && (scout.spot.x != before.x || scout.spot.y != before.y)) moved = true;
        before = scout.spot;
    }
    PURR_CHECK(moved);
    PURR_CHECK(furthest_flat <= 1.00001f && furthest_flat > 0.99f);
    PURR_CHECK(furthest_round <= 1.00001f && furthest_round > 0.99f);
    PURR_CHECK(flat / ROLLS > 0.65 && flat / ROLLS < 0.685);
    PURR_CHECK(round / ROLLS > 0.735 && round / ROLLS < 0.765);
    purr_world_free(&world);
}

// `Rect.MinMaxRect(xmin, ymin, xmax, ymax)`: Unity's own bits.
PURR_TEST(identity_math_a_rect_from_its_corners_is_unitys)
{
    start();
    purr_world_tick(&world);
    Scout scout = purr_get_Scout(&world, SCOUT);
    PURR_CHECK(scout.bounds.x == -2.0f && scout.bounds.y == -1.0f && scout.bounds.width == 4.0f && scout.bounds.height == 4.0f);
    int same = 0;
    for (int i = 0; i < ROWS(UNITY_RECT); i++) {
        const uint32_t *row = UNITY_RECT[i];
        scout = purr_get_Scout(&world, SCOUT);
        scout.low = (purr_float2){number(row[0]), number(row[1])};
        scout.high = (purr_float2){number(row[2]), number(row[3])};
        PURR_REQUIRE(purr_set_Scout(&world, SCOUT, scout));
        purr_world_tick(&world);
        const purr_rect got = purr_get_Scout(&world, SCOUT).bounds;
        if (bits(got.x) == row[4] && bits(got.y) == row[5] && bits(got.width) == row[6] && bits(got.height) == row[7]) same++;
    }
    PURR_CHECK(same == ROWS(UNITY_RECT));
    purr_world_free(&world);
}

// `Mathf.SmoothDamp` and `Mathf.SmoothDampAngle` against Unity's own results, bit for bit: with every argument
// given; with no step given where Unity's step was the tick's; and with no limit given where Unity's limit was
// infinity (as the largest float, which is also what `Mathf.Infinity` written lowers to).
PURR_TEST(identity_math_smooth_damp_is_unitys_bit_for_bit)
{
    start();
    int all = 0, limited = 0, limited_rows = 0, free_rows = 0, free = 0, unlimited = 0, zero_steps = 0, zero_times = 0;
    for (int i = 0; i < ROWS(UNITY_SMOOTH); i++) {
        const uint32_t *row = UNITY_SMOOTH[i];
        Follower f = purr_get_Follower(&world, FOLLOWER);
        f.target = number(row[1]);
        f.smoothTime = number(row[3]);
        f.maxSpeed = limit(row[4]);
        f.step = number(row[5]);
        f.all = f.limited = f.free = f.unlimited = number(row[0]);
        f.allVelocity = f.limitedVelocity = f.freeVelocity = f.unlimitedVelocity = number(row[2]);
        PURR_REQUIRE(purr_set_Follower(&world, FOLLOWER, f));
        purr_world_tick(&world);
        f = purr_get_Follower(&world, FOLLOWER);
        if (bits(f.all) == row[6] && bits(f.allVelocity) == row[7]) all++;
        else printf("    SmoothDamp row %d: %08x %08x, Unity's %08x %08x\n", i, (unsigned)bits(f.all), (unsigned)bits(f.allVelocity), (unsigned)row[6], (unsigned)row[7]);
        if (row[5] == 0) zero_steps++;
        if (row[3] == 0) zero_times++;
        if (row[5] != SIXTIETH) continue;
        limited_rows++;
        if (bits(f.limited) == row[6] && bits(f.limitedVelocity) == row[7]) limited++;
        if (row[4] != INFINITE) continue;
        free_rows++;
        if (bits(f.free) == row[6] && bits(f.freeVelocity) == row[7]) free++;
        if (bits(f.unlimited) == row[6] && bits(f.unlimitedVelocity) == row[7]) unlimited++;
    }
    PURR_CHECK(all == ROWS(UNITY_SMOOTH));
    PURR_CHECK(zero_steps >= 3 && zero_times >= 5); // (The rows have what they are said to)
    PURR_CHECK(limited_rows >= 40 && limited == limited_rows);
    PURR_CHECK(free_rows >= 8 && free == free_rows && unlimited == free_rows);

    int angle = 0, angle_limited = 0, angle_limited_rows = 0, angle_free = 0, angle_free_rows = 0;
    for (int i = 0; i < ROWS(UNITY_SMOOTH_ANGLE); i++) {
        const uint32_t *row = UNITY_SMOOTH_ANGLE[i];
        Follower f = purr_get_Follower(&world, FOLLOWER);
        f.target = number(row[1]);
        f.smoothTime = number(row[3]);
        f.turnSpeed = limit(row[4]);
        f.step = number(row[5]);
        f.angle = f.angleLimited = f.angleFree = number(row[0]);
        f.angleVelocity = f.angleLimitedVelocity = f.angleFreeVelocity = number(row[2]);
        PURR_REQUIRE(purr_set_Follower(&world, FOLLOWER, f));
        purr_world_tick(&world);
        f = purr_get_Follower(&world, FOLLOWER);
        if (bits(f.angle) == row[6] && bits(f.angleVelocity) == row[7]) angle++;
        else printf("    SmoothDampAngle row %d: %08x %08x, Unity's %08x %08x\n", i, (unsigned)bits(f.angle), (unsigned)bits(f.angleVelocity), (unsigned)row[6], (unsigned)row[7]);
        if (row[5] != SIXTIETH) continue;
        angle_limited_rows++;
        if (bits(f.angleLimited) == row[6] && bits(f.angleLimitedVelocity) == row[7]) angle_limited++;
        if (row[4] != INFINITE) continue;
        angle_free_rows++;
        if (bits(f.angleFree) == row[6] && bits(f.angleFreeVelocity) == row[7]) angle_free++;
    }
    PURR_CHECK(angle == ROWS(UNITY_SMOOTH_ANGLE));
    PURR_CHECK(angle_limited_rows >= 25 && angle_limited == angle_limited_rows);
    PURR_CHECK(angle_free_rows >= 5 && angle_free == angle_free_rows);

    // A value at its target over a step of nothing keeps its speed, as Unity's own code has it from 6000.3 on
    // (before, the speed was nothing over nothing, no number): none of Unity's rows above is one, so it is held here
    Follower f = purr_get_Follower(&world, FOLLOWER);
    f.target = f.all = 3.0f;
    f.allVelocity = 2.0f;
    f.smoothTime = 0.3f;
    f.maxSpeed = 5.0f;
    f.step = 0.0f;
    PURR_REQUIRE(purr_set_Follower(&world, FOLLOWER, f));
    purr_world_tick(&world);
    f = purr_get_Follower(&world, FOLLOWER);
    PURR_CHECK(f.all == 3.0f && f.allVelocity == 2.0f);
    purr_world_free(&world);
}

static bool same2(purr_float2 got, const uint32_t *unity)
{
    return bits(got.x) == unity[0] && bits(got.y) == unity[1];
}

static bool same3(purr_float3 got, const uint32_t *unity)
{
    return bits(got.x) == unity[0] && bits(got.y) == unity[1] && bits(got.z) == unity[2];
}

// `Vector2.SmoothDamp` and `Vector3.SmoothDamp` the same way.
PURR_TEST(identity_math_smooth_damp_of_vectors_is_unitys_bit_for_bit)
{
    start();
    int flat = 0, flat_limited = 0, flat_free = 0, limited_rows = 0, free_rows = 0;
    for (int i = 0; i < ROWS(UNITY_SMOOTH2); i++) {
        const uint32_t *row = UNITY_SMOOTH2[i];
        Follower f = purr_get_Follower(&world, FOLLOWER);
        f.target2 = (purr_float2){number(row[2]), number(row[3])};
        f.smoothTime = number(row[6]);
        f.maxSpeed = limit(row[7]);
        f.step = number(row[8]);
        f.flat = f.flatLimited = f.flatFree = (purr_float2){number(row[0]), number(row[1])};
        f.flatVelocity = f.flatLimitedVelocity = f.flatFreeVelocity = (purr_float2){number(row[4]), number(row[5])};
        PURR_REQUIRE(purr_set_Follower(&world, FOLLOWER, f));
        purr_world_tick(&world);
        f = purr_get_Follower(&world, FOLLOWER);
        if (same2(f.flat, row + 9) && same2(f.flatVelocity, row + 11)) flat++;
        else printf("    Vector2.SmoothDamp row %d differs from Unity's\n", i);
        if (row[8] != SIXTIETH) continue;
        limited_rows++;
        if (same2(f.flatLimited, row + 9) && same2(f.flatLimitedVelocity, row + 11)) flat_limited++;
        if (row[7] != INFINITE) continue;
        free_rows++;
        if (same2(f.flatFree, row + 9) && same2(f.flatFreeVelocity, row + 11)) flat_free++;
    }
    PURR_CHECK(flat == ROWS(UNITY_SMOOTH2));
    PURR_CHECK(limited_rows >= 20 && flat_limited == limited_rows);
    PURR_CHECK(free_rows >= 4 && flat_free == free_rows);

    int at = 0, at_limited = 0, at_free = 0;
    limited_rows = free_rows = 0;
    for (int i = 0; i < ROWS(UNITY_SMOOTH3); i++) {
        const uint32_t *row = UNITY_SMOOTH3[i];
        Follower f = purr_get_Follower(&world, FOLLOWER);
        f.target3 = (purr_float3){number(row[3]), number(row[4]), number(row[5])};
        f.smoothTime = number(row[9]);
        f.maxSpeed = limit(row[10]);
        f.step = number(row[11]);
        f.at = f.atLimited = f.atFree = (purr_float3){number(row[0]), number(row[1]), number(row[2])};
        f.atVelocity = f.atLimitedVelocity = f.atFreeVelocity = (purr_float3){number(row[6]), number(row[7]), number(row[8])};
        PURR_REQUIRE(purr_set_Follower(&world, FOLLOWER, f));
        purr_world_tick(&world);
        f = purr_get_Follower(&world, FOLLOWER);
        if (same3(f.at, row + 12) && same3(f.atVelocity, row + 15)) at++;
        else printf("    Vector3.SmoothDamp row %d differs from Unity's\n", i);
        if (row[11] != SIXTIETH) continue;
        limited_rows++;
        if (same3(f.atLimited, row + 12) && same3(f.atLimitedVelocity, row + 15)) at_limited++;
        if (row[10] != INFINITE) continue;
        free_rows++;
        if (same3(f.atFree, row + 12) && same3(f.atFreeVelocity, row + 15)) at_free++;
    }
    PURR_CHECK(at == ROWS(UNITY_SMOOTH3));
    PURR_CHECK(limited_rows >= 20 && at_limited == limited_rows);
    PURR_CHECK(free_rows >= 4 && at_free == free_rows);
    purr_world_free(&world);
}

// A value eased from tick to tick comes to its target and stays, and the entity's own place eased with its speed in
// a local (reset each tick, so it never gathers any) trails one whose speed is kept.
PURR_TEST(identity_math_a_value_eased_arrives)
{
    start();
    purr_world_tick(&world);
    Follower f = purr_get_Follower(&world, FOLLOWER);
    Transform transform = purr_get_Transform(&world, FOLLOWER);
    // The first step from rest is the same with the speed in a field and in a local
    PURR_CHECK(transform.localPosition.x == f.atFree.x && transform.localPosition.y == f.atFree.y && transform.localPosition.z == f.atFree.z);
    PURR_CHECK(f.free > 0.0f && f.free < 0.1f && f.freeVelocity > 0.0f);
    PURR_CHECK(f.free == f.unlimited && f.freeVelocity == f.unlimitedVelocity);
    PURR_CHECK(f.limited > 0.0f && f.limited < f.free); // The limit holds it back: 5 a second, toward 10 away
    // With no step given the step is the tick's, a sixtieth, whatever the class's own `step` (a fiftieth) is: the
    // form that is given `step` has gone farther
    PURR_CHECK(f.all > f.limited && f.angle > f.angleLimited && f.flat.x > f.flatLimited.x && f.at.x > f.atLimited.x);
    // 350 toward 10 goes up through 360, the short way
    PURR_CHECK(f.angleFree > 350.0f && f.angleFree < 351.0f);
    for (int i = 0; i < 600; i++) purr_world_tick(&world);
    f = purr_get_Follower(&world, FOLLOWER);
    transform = purr_get_Transform(&world, FOLLOWER);
    PURR_CHECK(fabsf(f.free - 10.0f) < 0.001f && fabsf(f.limited - 10.0f) < 0.001f && fabsf(f.freeVelocity) < 0.01f);
    PURR_CHECK(fabsf(f.angleFree - 370.0f) < 0.01f && fabsf(f.angleLimited - 370.0f) < 0.01f);
    PURR_CHECK(fabsf(f.atFree.x - 1.0f) < 0.001f && fabsf(f.atFree.y - 2.0f) < 0.001f && fabsf(f.atFree.z + 2.0f) < 0.001f);
    PURR_CHECK(fabsf(f.flatFree.x - 3.0f) < 0.001f && fabsf(f.flatFree.y + 4.0f) < 0.001f);
    // ...and the place whose speed is forgotten every tick is still on its way, ten seconds on
    PURR_CHECK(transform.localPosition.x > 0.9f && transform.localPosition.x < 0.999f && transform.localPosition.z < -1.8f && transform.localPosition.z > -1.998f);
    purr_world_free(&world);
}

// The turn between two angles in degrees, the short way: 359.9999 and 0.0001 are 0.0002 apart.
static float apart(float a, float b)
{
    float d = fmodf(fabsf(a - b), 360.0f);
    return d > 180.0f ? 360.0f - d : d;
}

static purr_quaternion rotation_of(const uint32_t *row)
{
    return (purr_quaternion){{number(row[0]), number(row[1]), number(row[2]), number(row[3])}};
}

// How far the angles the helper gives are from Unity's, over a table's rows: the worst of any one angle, and how
// many rows gave Unity's bits. `flat` counts the rows where both give no z (the pole's rule).
static float worst_angle(const uint32_t rows[][7], int count, int *same, int *flat, int *flat_unity)
{
    float worst = 0;
    for (int i = 0; i < count; i++) {
        Turret t = purr_get_Turret(&world, TURRET);
        t.rotation = rotation_of(rows[i]);
        purr_set_Turret(&world, TURRET, t);
        purr_world_tick(&world);
        t = purr_get_Turret(&world, TURRET);
        const float unity[3] = {number(rows[i][4]), number(rows[i][5]), number(rows[i][6])};
        const float got[3] = {t.angles.x, t.angles.y, t.angles.z};
        bool exact = true;
        for (int k = 0; k < 3; k++) {
            const float d = apart(got[k], unity[k]);
            if (!(d <= worst)) worst = d; // (A NaN is the worst)
            exact = exact && bits(got[k]) == rows[i][4 + k];
            // Each from a little under 0 up to a little under 360, as Unity's are (its own last step on each angle)
            if (!(got[k] >= -0.0058f && got[k] <= 359.9943f)) worst = 360.0f;
        }
        if (exact && same) (*same)++;
        if (apart(got[0], unity[0]) > 0.05f || apart(got[1], unity[1]) > 0.05f || apart(got[2], unity[2]) > 0.05f)
            printf("    row %d (%08x %08x %08x %08x): %.6f %.6f %.6f, Unity's %.6f %.6f %.6f\n", i, (unsigned)rows[i][0], (unsigned)rows[i][1], (unsigned)rows[i][2],
                   (unsigned)rows[i][3], (double)got[0], (double)got[1], (double)got[2], (double)unity[0], (double)unity[1], (double)unity[2]);
        if (flat_unity && unity[2] == 0.0f) (*flat_unity)++;
        if (flat && unity[2] == 0.0f && got[2] == 0.0f) (*flat)++;
        // `rotation.eulerAngles.y` is the second of the three
        if (t.yaw != t.angles.y) worst = 360.0f;
    }
    return worst;
}

// `rotation.eulerAngles` against Unity's own: Unity's is native code whose asin and atan2 are its C library's, so
// the angles are held to a tolerance and not to bits (most rows are its bits all the same). Away from the poles, a
// thousandth of a degree; within a degree of straight up and down, where the angle about x is the arc sine of a
// number near 1 and one step of that number is thousandths of a degree, a hundredth. At a pole the helper must
// take Unity's branch row for row, which it does by making the rotation a unit one as Unity's results say it
// does. The printed numbers say how near they are.
PURR_TEST(identity_math_a_rotations_angles_are_unitys)
{
    start();
    int same_named = 0, same_unit = 0, same_loose = 0, same_pole = 0, flat = 0, flat_unity = 0;
    const float named = worst_angle(UNITY_EULER, ROWS(UNITY_EULER), &same_named, NULL, NULL);
    const float unit = worst_angle(UNITY_EULER_UNIT, ROWS(UNITY_EULER_UNIT), &same_unit, NULL, NULL);
    const float loose = worst_angle(UNITY_EULER_LOOSE, ROWS(UNITY_EULER_LOOSE), &same_loose, NULL, NULL);
    const float pole = worst_angle(UNITY_EULER_POLE, ROWS(UNITY_EULER_POLE), &same_pole, &flat, &flat_unity);
    printf("    eulerAngles from Unity's: named %.6f degrees at most (%d of %d the same bits), unit %.6f (%d of %d), "
           "not unit %.6f (%d of %d), near the poles %.6f (%d of %d; no z in %d of Unity's %d)\n",
           (double)named, same_named, ROWS(UNITY_EULER), (double)unit, same_unit, ROWS(UNITY_EULER_UNIT),
           (double)loose, same_loose, ROWS(UNITY_EULER_LOOSE), (double)pole, same_pole, ROWS(UNITY_EULER_POLE), flat, flat_unity);
    PURR_CHECK(named < 0.001f);
    PURR_CHECK(unit < 0.001f);
    PURR_CHECK(loose < 0.001f);
    PURR_CHECK(pole < 0.01f);
    // Most rows are Unity's bits in all three angles
    PURR_CHECK(same_unit * 2 > ROWS(UNITY_EULER_UNIT) && same_named * 2 > ROWS(UNITY_EULER));
    // At a pole Unity gives no z, and y the whole turn about the up axis: so does the helper, row for row
    PURR_CHECK(flat_unity >= 20 && flat == flat_unity);

    // A turn about the up axis a hair under a whole one: straight up, the rotation's four numbers negated, with a
    // little yaw. At a pole y is 2 * atan2(y, w), here 359.9984 degrees, which is over what Unity's last step lets
    // stand (359.99426), so a turn is taken and the angle is a little under 0. This rotation is made by hand: none
    // of the 3,838 Unity gave reaches that step, which is Unity's own C# (`Internal_MakePositive`), so what is held
    // is that step's result and not a number Unity printed.
    Turret t = purr_get_Turret(&world, TURRET);
    t.rotation = (purr_quaternion){{-0.70710677f, 0.00001f, 0.0f, -0.70710677f}};
    PURR_REQUIRE(purr_set_Turret(&world, TURRET, t));
    purr_world_tick(&world);
    t = purr_get_Turret(&world, TURRET);
    PURR_CHECK(fabsf(t.angles.x - 90.0f) < 0.01f && t.angles.z == 0.0f);
    PURR_CHECK(t.angles.y < 0.0f && t.angles.y >= -0.0058f && fabsf(t.angles.y + 0.0016206f) < 0.0001f);
    purr_world_free(&world);
}

// `made.eulerAngles = angles;` is `made = Quaternion.Euler(angles);`, held against Unity's (a rotation and its
// negative are the same rotation), and the entity's own rotation set from angles reads back by either name.
PURR_TEST(identity_math_a_rotations_angles_are_set)
{
    start();
    float worst = 0;
    for (int i = 0; i < ROWS(UNITY_FROM_EULER); i++) {
        const uint32_t *row = UNITY_FROM_EULER[i];
        Turret t = purr_get_Turret(&world, TURRET);
        t.set = (purr_float3){number(row[0]), number(row[1]), number(row[2])};
        PURR_REQUIRE(purr_set_Turret(&world, TURRET, t));
        purr_world_tick(&world);
        const purr_float4 got = purr_get_Turret(&world, TURRET).made.value;
        const float unity[4] = {number(row[3]), number(row[4]), number(row[5]), number(row[6])};
        const float dot = got.x * unity[0] + got.y * unity[1] + got.z * unity[2] + got.w * unity[3];
        const float sign = dot < 0 ? -1.0f : 1.0f;
        const float d[4] = {got.x - sign * unity[0], got.y - sign * unity[1], got.z - sign * unity[2], got.w - sign * unity[3]};
        for (int k = 0; k < 4; k++)
            if (!(fabsf(d[k]) <= worst)) worst = fabsf(d[k]);
    }
    printf("    Quaternion.Euler from Unity's: %.9f at most in any of a rotation's four numbers\n", (double)worst);
    PURR_CHECK(worst < 0.00001f);

    // `turned.eulerAngles = new Vector3(set.x, yaw + 90f, 0f); transform.localRotation = turned;` with the turret's
    // `rotation` 40 degrees about y: the next tick reads the entity's own rotation back, 30 about x and 130 about y
    Turret t = purr_get_Turret(&world, TURRET);
    t.rotation = (purr_quaternion){{0.0f, 0.34202015f, 0.0f, 0.9396926f}};
    t.set = (purr_float3){30.0f, 0.0f, 0.0f};
    PURR_REQUIRE(purr_set_Turret(&world, TURRET, t));
    purr_world_tick(&world);
    purr_world_tick(&world);
    t = purr_get_Turret(&world, TURRET);
    PURR_CHECK(apart(t.yaw, 40.0f) < 0.001f);
    PURR_CHECK(apart(t.own.x, 30.0f) < 0.001f && apart(t.own.y, 130.0f) < 0.001f && apart(t.own.z, 0.0f) < 0.001f);
    PURR_CHECK(apart(t.tilt, 30.0f) < 0.001f);
    // `doubled.eulerAngles = set + set;`: 60 degrees about x, whose half's sine is a half
    PURR_CHECK(fabsf(t.doubled.value.x - 0.5f) < 0.00001f && fabsf(t.doubled.value.w - 0.8660254f) < 0.00001f && t.doubled.value.y == 0.0f);
    // A tilt down is past 180 as Unity gives it, which the method brings under 0: `if (tilt > 180f) tilt -= 360f;`
    t.set = (purr_float3){-30.0f, 0.0f, 0.0f};
    PURR_REQUIRE(purr_set_Turret(&world, TURRET, t));
    purr_world_tick(&world);
    purr_world_tick(&world);
    t = purr_get_Turret(&world, TURRET);
    PURR_CHECK(apart(t.own.x, 330.0f) < 0.001f && t.own.x > 300.0f && fabsf(t.tilt + 30.0f) < 0.001f);
    purr_world_free(&world);
}
