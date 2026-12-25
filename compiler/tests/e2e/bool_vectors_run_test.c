// Unity.Mathematics' vectors of bools, for a game written in C# (compiler/csharp/tests/bool-vectors, whose lowered
// Purr this is). Purr has no vector of bools, and the lowering writes each form as what Purr has: its own compare of
// two vectors, a function that compares part by part, or a vector of 1s and 0s. Every answer here is held to the one
// C gives part by part from the C#, which is what Unity.Mathematics does: a NaN is equal to nothing and less than
// nothing, a negative zero is equal to zero.

#include <math.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

typedef struct inputs {
    purr_float3 a, b, lo, hi;
    purr_int3 i, j;
    purr_double2 wide, wider;
    purr_float4 four;
    bool flag;
} inputs;

static const inputs cases[] = {
    // Every part less, and inside
    {{1, 2, 3}, {2, 3, 4}, {0, 0, 0}, {5, 5, 5}, {1, 2, 3}, {1, 2, 3}, {1, 2}, {2, 3}, {0, 0, 0, 2}, false},
    // Every part equal
    {{1, 2, 3}, {1, 2, 3}, {1, 2, 3}, {1, 2, 3}, {0, 0, 0}, {3, -1, 0}, {1, 2}, {1, 3}, {1, 1, 1, 1}, false},
    // A part less, a part more and a part equal
    {{1, 5, 3}, {2, 3, 3}, {0, 0, 0}, {4, 4, 4}, {3, 0, -2}, {4, 0, -3}, {5, 1}, {6, 0}, {2, 0, 0, 0}, true},
    // The same NaN in both: equal to nothing
    {{NAN, 1, 2}, {NAN, 1, 2}, {0, 0, 0}, {5, 5, 5}, {0, 0, 3}, {0, 0, 2}, {NAN, 0}, {1, 1}, {NAN, NAN, NAN, NAN}, false},
    // A negative zero beside a zero: equal, and not other than zero
    {{-0.0f, 1, 2}, {0.0f, 1, 2}, {0, 0, 0}, {5, 5, 5}, {0, 0, 0}, {0, 0, 0}, {-0.0, 0}, {0.0, 1}, {1, 1, 1, 1.5f}, true},
    // Every part under what it is held to: the first side of each `&` fails
    {{-1, -2, -3}, {9, 9, 9}, {0, 0, 0}, {5, 5, 5}, {-1, -1, -1}, {0, 0, 0}, {0, 0}, {0, 0}, {0, 0, 0, 0}, false},
    // Every part over
    {{7, 8, 9}, {1, 1, 1}, {0, 0, 0}, {5, 5, 5}, {5, 6, 7}, {1, 2, 3}, {3, 3}, {1, 4}, {-1, -2, -3, -4}, true},
    // A NaN in what a part is compared with
    {{1, 2, 3}, {2, NAN, 4}, {0, NAN, 0}, {5, 5, NAN}, {1, 0, 1}, {0, 1, 0}, {1, 1}, {2, NAN}, {0, 3, 0, 0}, false},
    // Zeros
    {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 3, 0}, {0, 3, 0}, {0, 0}, {1, 1}, {1, 1, 1, 1}, true},
};

typedef struct mask { bool p[3]; } mask;

#define PARTS(left, op, right) ((mask){{(left).x op (right).x, (left).y op (right).y, (left).z op (right).z}})

static bool all(const mask m) { return m.p[0] && m.p[1] && m.p[2]; }
static bool any(const mask m) { return m.p[0] || m.p[1] || m.p[2]; }
static mask both(const mask a, const mask b) { return (mask){{a.p[0] && b.p[0], a.p[1] && b.p[1], a.p[2] && b.p[2]}}; }
static mask either(const mask a, const mask b) { return (mask){{a.p[0] || b.p[0], a.p[1] || b.p[1], a.p[2] || b.p[2]}}; }
static mask one(const mask a, const mask b) { return (mask){{a.p[0] != b.p[0], a.p[1] != b.p[1], a.p[2] != b.p[2]}}; }
static mask alike(const mask a, const mask b) { return (mask){{a.p[0] == b.p[0], a.p[1] == b.p[1], a.p[2] == b.p[2]}}; }
static mask not(const mask a) { return (mask){{!a.p[0], !a.p[1], !a.p[2]}}; }
static mask every(const bool value) { return (mask){{value, value, value}}; }

static purr_world world;

static purr_entity probe(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Probe(&world, e)) return e;
    }
    return (purr_entity){0};
}

// One tick with a case's values: what every system left
static Probe run(const inputs *in, int32_t *steps)
{
    Probe p = purr_get_Probe(&world, probe());
    p.a = in->a;
    p.b = in->b;
    p.lo = in->lo;
    p.hi = in->hi;
    p.i = in->i;
    p.j = in->j;
    p.wide = in->wide;
    p.wider = in->wider;
    p.four = in->four;
    p.flag = in->flag;
    *steps = p.steps;
    PURR_CHECK(purr_set_Probe(&world, probe(), p));
    purr_world_tick(&world);
    return purr_get_Probe(&world, probe());
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
}

#define CASES (int)(sizeof cases / sizeof cases[0])

// math.all(a == b) and math.any(a != b), which are Purr's own compare of two vectors, and a.Equals(b)
PURR_TEST(bool_vectors_run_whole_compares_are_every_part_and_any_part)
{
    start();
    for (int k = 0; k < CASES; k++) {
        const inputs *in = &cases[k];
        int32_t steps;
        const Probe p = run(in, &steps);
        PURR_CHECK(p.allEqual == all(PARTS(in->a, ==, in->b)));
        PURR_CHECK(p.anyDiffers == any(PARTS(in->a, !=, in->b)));
        PURR_CHECK(p.same == all(PARTS(in->a, ==, in->b)));
        PURR_CHECK(p.intsEqual == all(PARTS(in->i, ==, in->j)));
    }
    // The NaN: C#'s answer, not that of the same bits
    PURR_CHECK(isnan(cases[3].a.x) && !all(PARTS(cases[3].a, ==, cases[3].b)));
    purr_world_free(&world);
}

// math.any and math.all of one comparison, made part by part
PURR_TEST(bool_vectors_run_a_comparison_is_made_part_by_part)
{
    start();
    for (int k = 0; k < CASES; k++) {
        const inputs *in = &cases[k];
        int32_t steps;
        const Probe p = run(in, &steps);
        PURR_CHECK(p.anyEqual == any(PARTS(in->a, ==, in->b)));
        PURR_CHECK(p.allDiffer == all(PARTS(in->a, !=, in->b)));
        PURR_CHECK(p.allLess == all(PARTS(in->a, <, in->b)));
        PURR_CHECK(p.anyLess == any(PARTS(in->a, <, in->b)));
        PURR_CHECK(p.allLessOrEqual == all(PARTS(in->a, <=, in->b)));
        PURR_CHECK(p.anyGreater == any(PARTS(in->a, >, in->b)));
        PURR_CHECK(p.allGreaterOrEqual == all(PARTS(in->a, >=, in->b)));
        PURR_CHECK(p.intsLess == any(PARTS(in->i, <, in->j)));
        PURR_CHECK(p.doubles == (in->wide.x < in->wider.x && in->wide.y < in->wider.y));
        PURR_CHECK(p.fours == (in->four.x > 1.0f || in->four.y > 1.0f || in->four.z > 1.0f || in->four.w > 1.0f));
        PURR_CHECK(p.number == ((in->a.x > 0.0f && in->a.y > 0.0f && in->a.z > 0.0f) && (3 == in->i.x || 3 == in->i.y || 3 == in->i.z)));
    }
    purr_world_free(&world);
}

// `&`, `|` and `!` under math.all and math.any, and those of a vector of numbers
PURR_TEST(bool_vectors_run_joined_tests_are_those_of_the_parts)
{
    start();
    for (int k = 0; k < CASES; k++) {
        const inputs *in = &cases[k];
        int32_t steps;
        const Probe p = run(in, &steps);
        const mask in_range = both(PARTS(in->a, >=, in->lo), PARTS(in->a, <=, in->hi));
        PURR_CHECK(p.inside == all(in_range));
        PURR_CHECK(p.outside == any(either(PARTS(in->a, <, in->lo), PARTS(in->a, >, in->hi))));
        PURR_CHECK(p.notAll == any(not(PARTS(in->a, <, in->b))));
        PURR_CHECK(p.notAny == all(not(PARTS(in->a, <, in->b))));
        PURR_CHECK(p.both == any(in_range));
        PURR_CHECK(p.nonzero == (in->i.x != 0 || in->i.y != 0 || in->i.z != 0));
        PURR_CHECK(p.everyNonzero == (in->a.x != 0.0f && in->a.y != 0.0f && in->a.z != 0.0f));
        PURR_CHECK(p.passed == all(both(PARTS(in->a, <, in->hi), not(PARTS(in->a, <, in->b)))));
    }
    purr_world_free(&world);
}

// A side that does something is worked out whatever the other says: one step for the `&`, one for math.select
PURR_TEST(bool_vectors_run_both_sides_are_worked_out)
{
    start();
    for (int k = 0; k < CASES; k++) {
        const inputs *in = &cases[k];
        int32_t steps;
        const Probe p = run(in, &steps);
        PURR_CHECK(p.worked == all(both(PARTS(in->a, >=, in->lo), PARTS(in->b, <=, in->hi))));
        const purr_float3 picked = in->flag ? in->b : in->a;
        PURR_CHECK(memcmp(&p.pickedWorked, &picked, sizeof picked) == 0);
        PURR_CHECK(p.steps == steps + 2);
    }
    purr_world_free(&world);
}

// A vector of bools kept in a local: its `|`, `^`, `!`, `==` and `&=`, one made of bools, a part read and set
PURR_TEST(bool_vectors_run_kept_ones_are_vectors_of_ones_and_zeros)
{
    start();
    for (int k = 0; k < CASES; k++) {
        const inputs *in = &cases[k];
        int32_t steps;
        const Probe p = run(in, &steps);
        const mask less = PARTS(in->a, <, in->b), more = PARTS(in->a, >, in->b);
        const mask any_way = either(less, more);
        PURR_CHECK(p.kept == all(one(any_way, less)));
        PURR_CHECK(p.flipped == any(not(any_way)));
        PURR_CHECK(p.part == (less.p[0] || more.p[1]));
        PURR_CHECK(p.made == any((mask){{!in->flag, less.p[1], less.p[2]}}));
        PURR_CHECK(p.compared == all(either(alike(less, more), every(in->flag))));
        mask joined = both(PARTS(in->a, >=, in->lo), PARTS(in->a, <=, in->hi));
        joined.p[2] = joined.p[2] || in->flag;
        PURR_CHECK(p.joined == all(joined));
        PURR_CHECK(p.chosen == any(in->flag ? less : every(false)));
        PURR_CHECK(p.oneOrOther == all(in->flag ? less : more));
    }
    purr_world_free(&world);
}

// math.select by a bool, and part by part by a vector of bools: the bits of what was chosen
PURR_TEST(bool_vectors_run_select_gives_one_or_the_other)
{
    start();
    for (int k = 0; k < CASES; k++) {
        const inputs *in = &cases[k];
        int32_t steps;
        const Probe p = run(in, &steps);
        const purr_float3 picked = in->flag ? in->b : in->a;
        PURR_CHECK(memcmp(&p.picked, &picked, sizeof picked) == 0);
        PURR_CHECK(p.one == (in->flag ? 2.0f : 1.0f));
        const purr_float3 by_parts = {in->a.x < in->b.x ? in->b.x : in->a.x, in->a.y < in->b.y ? in->b.y : in->a.y,
                                      in->a.z < in->b.z ? in->b.z : in->a.z};
        PURR_CHECK(memcmp(&p.pickedByParts, &by_parts, sizeof by_parts) == 0);
        const purr_int3 ints = {in->i.x < in->j.x ? in->j.x : in->i.x, in->i.y < in->j.y ? in->j.y : in->i.y,
                                in->i.z < in->j.z ? in->j.z : in->i.z};
        PURR_CHECK(memcmp(&p.pickedInts, &ints, sizeof ints) == 0);
        const purr_float3 or_zero = {in->a.x < in->b.x ? in->b.x : 0.0f, in->a.y < in->b.y ? in->b.y : 0.0f,
                                     in->a.z < in->b.z ? in->b.z : 0.0f};
        PURR_CHECK(memcmp(&p.pickedOrZero, &or_zero, sizeof or_zero) == 0);
    }
    purr_world_free(&world);
}
