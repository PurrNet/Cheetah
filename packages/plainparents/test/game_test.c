#include <math.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// An object given a place, a turn and a size on a plain parent (game.purr), against the same sums as matrices in 64 bits,
// and against what the engines have where it can be said by hand.

static purr_world w;

enum { UNREAL, GODOT, GODOT_2D };

typedef struct axes { double at[3][3]; } axes; // Its columns: where x, y and z go

static purr_quaternion turned(float x, float y, float z) // By degrees about z, then x, then y, as Godot's Euler
{
    const float h = 3.14159265358979f / 360.0f;
    const float sx = sinf(x * h), cx = cosf(x * h), sy = sinf(y * h), cy = cosf(y * h), sz = sinf(z * h), cz = cosf(z * h);
    return (purr_quaternion){{sx * cy * cz + cx * sy * sz, cx * sy * cz - sx * cy * sz, cx * cy * sz - sx * sy * cz, cx * cy * cz + sx * sy * sz}};
}

static axes axes_of(purr_quaternion turn, purr_float3 scale, purr_float3 skew)
{
    const double x = turn.value.x, y = turn.value.y, z = turn.value.z, s = turn.value.w;
    const double r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y + z * s), 2 * (x * z - y * s)}, // Columns
                            {2 * (x * y - z * s), 1 - 2 * (x * x + z * z), 2 * (y * z + x * s)},
                            {2 * (x * z + y * s), 2 * (y * z - x * s), 1 - 2 * (x * x + y * y)}};
    const double of[3][3] = {{scale.x, 0, 0}, {skew.x, scale.y, 0}, {skew.y, skew.z, scale.z}};
    axes out = {0};
    for (int c = 0; c < 3; c++)
        for (int k = 0; k < 3; k++)
            for (int i = 0; i < 3; i++) out.at[c][i] += r[k][i] * of[c][k];
    return out;
}

static axes on(const axes *a, const axes *b)
{
    axes out = {0};
    for (int c = 0; c < 3; c++)
        for (int k = 0; k < 3; k++)
            for (int i = 0; i < 3; i++) out.at[c][i] += a->at[k][i] * b->at[c][k];
    return out;
}

static bool near(double a, double b) { return fabs(a - b) < 2e-5 * (1 + fabs(b)); }
static bool near3(purr_float3 a, double x, double y, double z) { return near(a.x, x) && near(a.y, y) && near(a.z, z); }
static bool same3(purr_float3 a, purr_float3 b) { return memcmp(&a, &b, sizeof a) == 0; }
static bool same_turn(purr_quaternion a, purr_quaternion b) // Two ways to write one turn
{
    return fabs(fabs(a.value.x * b.value.x + a.value.y * b.value.y + a.value.z * b.value.z + a.value.w * b.value.w) - 1) < 1e-5;
}

static bool same_axes(const axes *a, const axes *b)
{
    for (int c = 0; c < 3; c++)
        for (int i = 0; i < 3; i++)
            if (fabs(a->at[c][i] - b->at[c][i]) > 2e-5) return false;
    return true;
}

static Place parent(purr_float3 at, purr_quaternion turn, purr_float3 scale, purr_float3 skew)
{
    Place p = {0};
    p.at = at;
    p.turn = turn;
    p.scale = scale;
    p.skew = skew;
    return p;
}

static void start(int engine)
{
    purr_world_init(&w, 1.0f / 60.0f);
    w.Asked.engine = engine;
}

static const purr_float3 NONE = {0, 0, 0}, ONE = {1, 1, 1};

#define PARENTS 9
static Place parents(int i)
{
    const purr_float3 at = {5, -2, 3};
    switch (i) {
    case 0: return parent(at, turned(0, 0, 0), ONE, NONE);
    case 1: return parent(at, turned(0, 90, 0), ONE, NONE);
    case 2: return parent(at, turned(20, 50, 35), ONE, NONE);
    case 3: return parent(at, turned(0, 0, 0), (purr_float3){2, 2, 2}, NONE);
    case 4: return parent(at, turned(20, 50, 35), (purr_float3){1, 2, 3}, NONE);
    case 5: return parent(at, turned(0, 0, 0), (purr_float3){-1, 1, 1}, NONE);
    case 6: return parent(at, turned(20, 50, 35), (purr_float3){1, -2, 1}, NONE);
    case 7: return parent(at, turned(20, 50, 35), (purr_float3){-1, 2, -3}, NONE);
    default: return parent(at, turned(20, 50, 35), (purr_float3){1, 2, 3}, (purr_float3){0.5f, -0.25f, 0.75f}); // One on another
    }
}

PURR_TEST(plainparents_a_place_on_it_and_back)
{
    start(UNREAL);
    for (int i = 0; i < PARENTS; i++) {
        const Place p = parents(i);
        w.Asked.on = p;
        w.Asked.at = (purr_float3){1, 2, -4};
        purr_world_tick(&w);
        const axes a = axes_of(p.turn, p.scale, p.skew);
        double there[3];
        for (int k = 0; k < 3; k++) there[k] = (double)(&p.at.x)[k] + a.at[0][k] * 1 + a.at[1][k] * 2 + a.at[2][k] * -4;
        PURR_CHECK(near3(w.Got.there.at, there[0], there[1], there[2]));
        PURR_CHECK(same3(w.Got.at, w.Asked.at)); // To the last digit, as code that asks whether it's there needs
        PURR_CHECK(near3(w.Got.atOnce, 1, 2, -4));
    }
}

PURR_TEST(plainparents_one_that_went_elsewhere_reads_where_it_is)
{
    start(UNREAL);
    w.Asked.on = parent((purr_float3){5, 0, 0}, turned(0, 90, 0), (purr_float3){2, 2, 2}, NONE);
    w.Asked.at = (purr_float3){1, 0, 0};
    w.Asked.move = (purr_float3){0, 1, -2}; // -2 along z is one more along its x
    purr_world_tick(&w);
    PURR_CHECK(near3(w.Got.there.at, 5, 1, -4));
    PURR_CHECK(near3(w.Got.at, 2, 0.5, 0));
}

PURR_TEST(plainparents_a_turn_and_a_size_are_read_as_given)
{
    for (int engine = UNREAL; engine <= GODOT; engine++) {
        start(engine);
        for (int i = 0; i < PARENTS; i++) {
            w.Asked.on = parents(i);
            w.Asked.turn = turned(10, -70, 25);
            w.Asked.size = (purr_float3){1, 1.5f, 0.5f};
            purr_world_tick(&w);
            PURR_CHECK(memcmp(&w.Got.own.turn, &w.Asked.turn, sizeof(purr_quaternion)) == 0);
            PURR_CHECK(same3(w.Got.own.size, w.Asked.size));
            if (engine == GODOT) continue;
            PURR_CHECK(same_turn(w.Got.onceOwn.turn, w.Asked.turn)); // Unreal's lose nothing on the way
            PURR_CHECK(near3(w.Got.onceOwn.size, 1, 1.5, 0.5));
        }
    }
}

// Godot has the axes themselves, and an object of the match has no skew. Its turn and size are those Godot reads from them:
// the lengths, and x where it points
PURR_TEST(plainparents_godots_turn_and_size_are_the_axes)
{
    start(GODOT);
    for (int i = 0; i < PARENTS; i++) {
        const Place p = parents(i);
        w.Asked.on = p;
        w.Asked.turn = turned(10, -70, 25);
        w.Asked.size = (purr_float3){1, 1.5f, 0.5f};
        purr_world_tick(&w);
        const axes a = axes_of(p.turn, p.scale, p.skew), b = axes_of(w.Asked.turn, w.Asked.size, NONE), all = on(&a, &b);
        const axes got = axes_of(w.Got.there.turn, w.Got.there.scale, NONE);
        for (int k = 0; k < 3; k++) PURR_CHECK(fabs(got.at[0][k] - all.at[0][k]) < 2e-5);
        for (int c = 0; c < 3; c++) {
            const double *v = all.at[c];
            PURR_CHECK(near(fabs((&w.Got.there.scale.x)[c]), sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])));
        }
        const bool uneven = i == 4 || i == 6 || i == 7 || i == 8;
        if (!uneven) PURR_CHECK(same_axes(&got, &all) && same_turn(w.Got.onceOwn.turn, w.Asked.turn));
        PURR_CHECK((w.Got.there.scale.x < 0) == (p.scale.x * p.scale.y * p.scale.z < 0));
    }
}

// What each engine says of an object turned by 90 degrees about z on a parent with x mirrored
PURR_TEST(plainparents_on_a_mirrored_one_each_engine_has_its_own)
{
    start(UNREAL);
    w.Asked.on = parent(NONE, turned(0, 0, 0), (purr_float3){-1, 1, 1}, NONE);
    w.Asked.turn = turned(0, 0, 90);
    purr_world_tick(&w);
    PURR_CHECK(same_turn(w.Got.there.turn, turned(0, 0, -90)));
    PURR_CHECK(near3(w.Got.there.scale, -1, 1, 1));

    w.Asked.engine = GODOT;
    purr_world_tick(&w);
    PURR_CHECK(near3(w.Got.there.scale, -1, -1, -1));
    const axes three = axes_of(w.Got.there.turn, w.Got.there.scale, NONE);
    PURR_CHECK(near(three.at[0][1], 1) && near(three.at[1][0], 1) && near(three.at[2][2], 1));

    w.Asked.engine = GODOT_2D;
    purr_world_tick(&w);
    PURR_CHECK(same_turn(w.Got.there.turn, turned(0, 0, 90)));
    PURR_CHECK(near3(w.Got.there.scale, 1, -1, 1));
    PURR_CHECK(same_turn(w.Got.onceOwn.turn, turned(0, 0, 90)) && near3(w.Got.onceOwn.size, 1, 1, 1));
}

// One of no size has all of it in one place, and what's on it reads zeros and no infinity
PURR_TEST(plainparents_one_of_no_size)
{
    for (int engine = UNREAL; engine <= GODOT_2D; engine++) {
        start(engine);
        w.Asked.on = parent((purr_float3){1, 2, 3}, turned(0, 90, 0), (purr_float3){2, 0, 1}, NONE);
        w.Asked.at = (purr_float3){1, 5, 0};
        purr_world_tick(&w);
        PURR_CHECK(near3(w.Got.there.at, 1, 2, 1));
        PURR_CHECK(near3(w.Got.atOnce, 1, 0, 0));
        PURR_CHECK(same_turn(w.Got.there.turn, turned(0, 90, 0)));
        PURR_CHECK(near3(w.Got.there.scale, 2, 0, 1));
        PURR_CHECK(near(w.Got.onceOwn.size.y, 0));
    }
}

// Unreal's Actor goes and leaves what's attached to it: a plain one on it stands where it stood
PURR_TEST(plainparents_one_on_another_stands_when_that_goes)
{
    start(UNREAL);
    w.Asked.goes = true;
    w.Asked.above = parent((purr_float3){10, 0, 0}, turned(0, 90, 0), (purr_float3){2, 2, 2}, NONE);
    w.Asked.on = parent((purr_float3){1, 0, 0}, turned(0, 0, 30), (purr_float3){1, 3, 1}, NONE);
    w.Asked.at = (purr_float3){1, 1, 1};
    purr_world_tick(&w);
    PURR_CHECK(near3(w.Got.stands.at, 10, 0, -2));
    PURR_CHECK(near3(w.Got.stands.scale, 2, 6, 2));
    const axes above = axes_of(w.Asked.above.turn, ONE, NONE), its = axes_of(w.Asked.on.turn, ONE, NONE), both = on(&above, &its);
    const axes got = axes_of(w.Got.stands.turn, ONE, NONE);
    PURR_CHECK(same_axes(&got, &both));
    PURR_CHECK(!w.Got.given); // Counted from elsewhere now
}
