#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "purr/random.h"
#include "purr_test.h"

// Random numbers (purr/random.h): every method stays in its range, a state of
// zero isn't stuck, seeds next to each other give sequences that have nothing
// to do with each other, and the numbers are spread as random ones are. What
// the bits are, on every platform, is in test_crossplatform.c.

#define DRAWS 200000

PURR_TEST(random_zero_state_is_not_stuck)
{
    purr_random r = {0};
    uint32_t seen[64];
    for (int i = 0; i < 64; i++) {
        seen[i] = purr_random_next(&r);
        PURR_CHECK(r.state != 0);
        for (int k = 0; k < i; k++) PURR_CHECK(seen[k] != seen[i]);
    }
}

PURR_TEST(random_ints_stay_in_range)
{
    purr_random r = purr_random_seeded(1);
    for (int i = 0; i < DRAWS; i++) {
        PURR_CHECK(purr_random_next_int(&r) >= 0);
        const int32_t die = purr_random_next_int_between(&r, 1, 7);
        PURR_CHECK(die >= 1 && die <= 6);
        const int32_t below = purr_random_next_int_below(&r, 52);
        PURR_CHECK(below >= 0 && below < 52);
        const int32_t negative = purr_random_next_int_between(&r, -5, 5);
        PURR_CHECK(negative >= -5 && negative < 5);
    }
    bool low = false, high = false;
    for (int i = 0; i < DRAWS; i++) {
        const int32_t any = purr_random_next_int_between(&r, INT32_MIN, INT32_MAX);
        PURR_CHECK(any < INT32_MAX);
        low |= any < -1000000000;
        high |= any > 1000000000;
    }
    PURR_CHECK(low && high);
}

// A range with nothing in it gives its start, and still steps the generator:
// what a call does to the state never depends on its arguments.
PURR_TEST(random_empty_ranges_give_their_start)
{
    purr_random r = purr_random_seeded(2);
    purr_random other = r;
    PURR_CHECK(purr_random_next_int_below(&r, 0) == 0);
    PURR_CHECK(purr_random_next_int_below(&r, -3) == 0);
    PURR_CHECK(purr_random_next_int_between(&r, 5, 5) == 5);
    PURR_CHECK(purr_random_next_int_between(&r, 5, 2) == 5);
    PURR_CHECK(purr_random_next_float_below(&r, 0.0f) == 0.0f);
    PURR_CHECK(purr_random_next_float_below(&r, -1.0f) == 0.0f);
    PURR_CHECK(purr_random_next_float_between(&r, 2.0f, 2.0f) == 2.0f);
    PURR_CHECK(purr_random_next_float_between(&r, 2.0f, 1.0f) == 2.0f);
    for (int i = 0; i < 8; i++) purr_random_next(&other);
    PURR_CHECK(r.state == other.state);
}

PURR_TEST(random_floats_stay_in_range)
{
    purr_random r = purr_random_seeded(3);
    float least = 1.0f, most = 0.0f;
    for (int i = 0; i < DRAWS; i++) {
        const float unit = purr_random_next_float(&r);
        PURR_CHECK(unit >= 0.0f && unit < 1.0f);
        if (unit < least) least = unit;
        if (unit > most) most = unit;
        const float below = purr_random_next_float_below(&r, 3.0f);
        PURR_CHECK(below >= 0.0f && below < 3.0f);
        const float between = purr_random_next_float_between(&r, -2.5f, 7.5f);
        PURR_CHECK(between >= -2.5f && between < 7.5f);
        // A range a float's steps are coarse in: rounding never gives its end
        const float coarse = purr_random_next_float_between(&r, 16777215.0f, 16777216.0f);
        PURR_CHECK(coarse >= 16777215.0f && coarse < 16777216.0f);
        const purr_float2 point = purr_random_next_float2_between(&r, (purr_float2){-1.0f, 10.0f}, (purr_float2){1.0f, 20.0f});
        PURR_CHECK(point.x >= -1.0f && point.x < 1.0f && point.y >= 10.0f && point.y < 20.0f);
        const purr_float3 corner = purr_random_next_float3(&r);
        PURR_CHECK(corner.x >= 0.0f && corner.x < 1.0f && corner.y >= 0.0f && corner.y < 1.0f && corner.z >= 0.0f && corner.z < 1.0f);
    }
    PURR_CHECK(least < 0.001f && most > 0.999f);
}

PURR_TEST(random_directions_have_length_one)
{
    purr_random r = purr_random_seeded(4);
    purr_float3 sum = {0};
    for (int i = 0; i < DRAWS; i++) {
        const purr_float2 flat = purr_random_next_float2_direction(&r);
        const float flat_length = purr_length_f2(flat);
        PURR_CHECK(flat_length > 0.9999f && flat_length < 1.0001f);
        const purr_float3 way = purr_random_next_float3_direction(&r);
        const float length = purr_length_f3(way);
        PURR_CHECK(length > 0.9999f && length < 1.0001f);
        sum = purr_add_f3(sum, way);
        const purr_quaternion turn = purr_random_next_quaternion_rotation(&r);
        const float norm = purr_dot_q(turn, turn);
        PURR_CHECK(norm > 0.9999f && norm < 1.0001f && turn.value.w >= 0.0f);
    }
    PURR_CHECK(purr_length_f3(sum) < (float)DRAWS * 0.01f);
}

PURR_TEST(random_numbers_are_spread_evenly)
{
    purr_random r = purr_random_seeded(5);
    uint32_t faces[6] = {0};
    uint32_t bits[31] = {0};
    uint32_t heads = 0;
    for (int i = 0; i < DRAWS; i++) {
        faces[purr_random_next_int_below(&r, 6)]++;
        const int32_t any = purr_random_next_int(&r);
        for (int b = 0; b < 31; b++) bits[b] += (uint32_t)(any >> b) & 1u;
        heads += purr_random_next_bool(&r) ? 1u : 0u;
    }
    for (int f = 0; f < 6; f++) PURR_CHECK(faces[f] > DRAWS / 6 - DRAWS / 100 && faces[f] < DRAWS / 6 + DRAWS / 100);
    for (int b = 0; b < 31; b++) PURR_CHECK(bits[b] > DRAWS / 2 - DRAWS / 100 && bits[b] < DRAWS / 2 + DRAWS / 100);
    PURR_CHECK(heads > DRAWS / 2 - DRAWS / 100 && heads < DRAWS / 2 + DRAWS / 100);
}

PURR_TEST(random_seeds_next_to_each_other_are_unrelated)
{
    enum { SEEDS = 4096 };
    static uint32_t first[SEEDS];
    uint32_t faces[6] = {0};
    for (int s = 0; s < SEEDS; s++) {
        purr_random r = purr_random_seeded(s);
        PURR_CHECK(r.state != 0);
        first[s] = purr_random_next(&r);
        faces[purr_random_next_int_below(&r, 6)]++;
    }
    uint32_t same = 0;
    for (int a = 0; a < SEEDS; a++) {
        for (int b = a + 1; b < SEEDS; b++) same += first[a] == first[b];
    }
    PURR_CHECK(same <= 2);
    for (int f = 0; f < 6; f++) PURR_CHECK(faces[f] > SEEDS / 6 - SEEDS / 20 && faces[f] < SEEDS / 6 + SEEDS / 20);
    PURR_CHECK(purr_random_seeded(7).state == purr_random_seeded(7).state);
    PURR_CHECK(purr_random_seeded(7).state != purr_random_seeded(-7).state);
}

PURR_TEST(random_places_are_their_own)
{
    const purr_entity e = {12, 3};
    const purr_random base = purr_random_place(99, 40, e, 256);
    PURR_CHECK(base.state != 0);
    PURR_CHECK(base.state == purr_random_place(99, 40, e, 256).state);
    PURR_CHECK(base.state != purr_random_place(98, 40, e, 256).state);
    PURR_CHECK(base.state != purr_random_place(99, 41, e, 256).state);
    PURR_CHECK(base.state != purr_random_place(99, 40, (purr_entity){13, 3}, 256).state);
    PURR_CHECK(base.state != purr_random_place(99, 40, (purr_entity){12, 5}, 256).state);
    PURR_CHECK(base.state != purr_random_place(99, 40, e, 257).state);
    uint32_t faces[6] = {0};
    for (uint32_t i = 0; i < 6000; i++) {
        purr_random r = purr_random_place(0, 7, (purr_entity){i, 1}, 256);
        faces[purr_random_next_int_below(&r, 6)]++;
    }
    for (int f = 0; f < 6; f++) PURR_CHECK(faces[f] > 900 && faces[f] < 1100);
    purr_random kept = purr_random_seeded(5);
    const int64_t before = kept.state;
    purr_random_seed_place(&kept, 99, 40, e, 256);
    PURR_CHECK(kept.state == before);
    purr_random fresh = {0};
    purr_random_seed_place(&fresh, 99, 40, e, 256);
    PURR_CHECK(fresh.state == base.state);
}

PURR_TEST(random_state_is_all_there_is)
{
    purr_random r = purr_random_seeded(11);
    for (int i = 0; i < 100; i++) purr_random_next(&r);
    purr_random copy;
    memcpy(&copy, &r, sizeof copy);
    PURR_CHECK(sizeof(purr_random) == 8);
    for (int i = 0; i < 100; i++) PURR_CHECK(purr_random_next_float(&r) == purr_random_next_float(&copy));
}
