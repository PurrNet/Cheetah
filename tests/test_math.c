#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/math.h"
#include "purr/color.h"
#include "purr/transfer_bytes.h"
#include "purr_test.h"

// Accuracy is measured against the C library in double precision. That's fine
// in tests: only simulation code must avoid the platform math library.

// Error of `got` in units in the last place of the float nearest to `want`.
static double ulp_error(const float got, const double want)
{
    if (isnan(want)) return isnan(got) ? 0.0 : 1e9;
    if (isinf(want)) return (isinf(got) && (got > 0) == (want > 0)) ? 0.0 : 1e9;
    const float ref = (float)want;
    float ulp = nextafterf(fabsf(ref), INFINITY) - fabsf(ref);
    if (ulp == 0.0f || isinf(ulp)) ulp = 0x1p-149f;
    return fabs((double)got - want) / ulp;
}

// Deterministic pseudo-random floats in [lo, hi].
static uint32_t rng_state = 12345;
static float rnd(const float lo, const float hi)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(rng_state >> 8) * 0x1p-24f;
}

typedef float (*unary_fn)(float);
typedef double (*unary_ref)(double);

static double max_error_unary(const unary_fn f, const unary_ref ref, const float lo, const float hi, const int samples)
{
    double worst = 0.0;
    for (int i = 0; i < samples; i++) {
        const float x = rnd(lo, hi);
        const double e = ulp_error(f(x), ref(x));
        if (e > worst) worst = e;
    }
    return worst;
}

// Samples spread over many orders of magnitude, for logs and large arguments.
static double max_error_unary_log(const unary_fn f, const unary_ref ref, const float lo_exp, const float hi_exp, const int samples)
{
    double worst = 0.0;
    for (int i = 0; i < samples; i++) {
        const float x = purr_exp2_f(rnd(lo_exp, hi_exp));
        const double e = ulp_error(f(x), ref(x));
        if (e > worst) worst = e;
    }
    return worst;
}

static double ref_exp2(const double x) { return exp2(x); }

#define MAX_ULP 1.0

PURR_TEST(math_sin_cos_accuracy)
{
    PURR_CHECK(max_error_unary(purr_sin_f, sin, -10.0f, 10.0f, 200000) <= MAX_ULP);
    PURR_CHECK(max_error_unary(purr_cos_f, cos, -10.0f, 10.0f, 200000) <= MAX_ULP);
    PURR_CHECK(max_error_unary(purr_sin_f, sin, -1e5f, 1e5f, 100000) <= MAX_ULP);
    PURR_CHECK(max_error_unary(purr_cos_f, cos, -1e5f, 1e5f, 100000) <= MAX_ULP);
    // Large arguments go through Payne-Hanek reduction.
    PURR_CHECK(max_error_unary_log(purr_sin_f, sin, 19.0f, 127.0f, 100000) <= MAX_ULP);
    PURR_CHECK(max_error_unary_log(purr_cos_f, cos, 19.0f, 127.0f, 100000) <= MAX_ULP);
}

PURR_TEST(math_tan_accuracy)
{
    PURR_CHECK(max_error_unary(purr_tan_f, tan, -1.5f, 1.5f, 100000) <= MAX_ULP);
    PURR_CHECK(max_error_unary(purr_tan_f, tan, -1000.0f, 1000.0f, 100000) <= MAX_ULP);
}

PURR_TEST(math_inverse_trig_accuracy)
{
    PURR_CHECK(max_error_unary(purr_asin_f, asin, -1.0f, 1.0f, 100000) <= MAX_ULP);
    PURR_CHECK(max_error_unary(purr_acos_f, acos, -1.0f, 1.0f, 100000) <= MAX_ULP);
    PURR_CHECK(max_error_unary(purr_atan_f, atan, -100.0f, 100.0f, 100000) <= MAX_ULP);
    PURR_CHECK(max_error_unary_log(purr_atan_f, atan, -60.0f, 60.0f, 100000) <= MAX_ULP);

    double worst = 0.0;
    for (int i = 0; i < 200000; i++) {
        const float y = rnd(-50.0f, 50.0f);
        const float x = rnd(-50.0f, 50.0f);
        const double e = ulp_error(purr_atan2_f(y, x), atan2(y, x));
        if (e > worst) worst = e;
    }
    PURR_CHECK(worst <= MAX_ULP);
}

PURR_TEST(math_exp_log_accuracy)
{
    PURR_CHECK(max_error_unary(purr_exp_f, exp, -100.0f, 88.0f, 200000) <= MAX_ULP);
    PURR_CHECK(max_error_unary(purr_exp2_f, ref_exp2, -140.0f, 127.0f, 200000) <= MAX_ULP);
    PURR_CHECK(max_error_unary_log(purr_log_f, log, -140.0f, 127.0f, 200000) <= MAX_ULP);
    PURR_CHECK(max_error_unary_log(purr_log2_f, log2, -140.0f, 127.0f, 200000) <= MAX_ULP);
    PURR_CHECK(max_error_unary_log(purr_log10_f, log10, -140.0f, 127.0f, 200000) <= MAX_ULP);

    double worst = 0.0;
    for (int i = 0; i < 200000; i++) {
        const float x = purr_exp2_f(rnd(-10.0f, 10.0f));
        const float y = rnd(-10.0f, 10.0f);
        const double e = ulp_error(purr_pow_f(x, y), pow(x, y));
        if (e > worst) worst = e;
    }
    PURR_CHECK(worst <= MAX_ULP);
}

PURR_TEST(math_clamp_nan_gives_the_lower_bound)
{
    PURR_CHECK(purr_clamp_f(NAN, -1.0f, 1.0f) == -1.0f);
    PURR_CHECK(purr_saturate_f(NAN) == 0.0f);
    const purr_float3 v = purr_clamp_f3((purr_float3){NAN, 5.0f, 0.5f}, (purr_float3){-1.0f, -1.0f, -1.0f},
                                        (purr_float3){1.0f, 1.0f, 1.0f});
    PURR_CHECK(v.x == -1.0f && v.y == 1.0f && v.z == 0.5f);
    PURR_CHECK(signbit(purr_clamp_f(-0.0f, 0.0f, 1.0f)));
    PURR_CHECK(purr_clamp_f(INFINITY, -1.0f, 1.0f) == 1.0f);
}

PURR_TEST(math_min_max_ignore_one_nan)
{
    PURR_CHECK(purr_min_f(NAN, 1.0f) == 1.0f && purr_min_f(1.0f, NAN) == 1.0f);
    PURR_CHECK(purr_max_f(NAN, 1.0f) == 1.0f && purr_max_f(1.0f, NAN) == 1.0f);
    PURR_CHECK(isnan(purr_min_f(NAN, NAN)));
    PURR_CHECK(purr_min_f(2.0f, 1.0f) == 1.0f && purr_max_f(2.0f, 1.0f) == 2.0f);
    PURR_CHECK(!signbit(purr_min_f(-0.0f, 0.0f))); // Unchanged: equal values give the second
    PURR_CHECK(purr_is_finite_f(1.0f) && purr_is_finite_f(-0.0f) && purr_is_finite_f(1e-45f));
    PURR_CHECK(!purr_is_finite_f(NAN) && !purr_is_finite_f(INFINITY) && !purr_is_finite_f(-INFINITY));
}

// What a plain loop's rows on threads go by for `m = Math.Min(m, v)` and `m = Math.Max(m, v)` (compiler/src/
// codegen.c, a row loop's folds): each run of
// rows keeps a least of its own, from a NaN, and one more Math.Min puts it to the variable. That's what the rows
// give the variable one at a time, bit for bit, whatever it and they hold: NaN of any bits, zeros of both signs,
// the infinities, equal values. Written with the value first, `m = Math.Min(v, m)`, it is once a row has set the
// run's (a run that set nothing leaves the variable alone). Checked here for every variable and every four values
// of these, split into two runs at every place: a change to purr_min_f that breaks it changes what those loops give.
#define FOLD_VALUES 9
#define FOLD_RUN 4

static float bits_f(const uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

static bool same_f(const float a, const float b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

static bool same_d(const double a, const double b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

PURR_TEST(math_min_max_of_runs_are_what_one_at_a_time_gives)
{
    static const uint32_t bits[FOLD_VALUES] = {0x7fc00001u, 0xffc00002u, 0x00000000u, 0x80000000u, 0x7f800000u,
                                               0xff800000u, 0x3f800000u, 0xbf800000u, 0x40000000u};
    float f[FOLD_VALUES];
    double d[FOLD_VALUES];
    for (int i = 0; i < FOLD_VALUES; i++) {
        f[i] = bits_f(bits[i]);
        d[i] = (double)f[i];
    }
    // (Two NaN doubles of different bits: the sign is theirs through any conversion)
    d[0] = copysign(d[0], 1.0);
    d[1] = copysign(d[1], -1.0);
    PURR_CHECK(isnan(d[0]) && isnan(d[1]) && !same_d(d[0], d[1]) && !same_f(f[0], f[1]));
    int runs = 1;
    for (int i = 0; i < FOLD_RUN; i++) runs *= FOLD_VALUES;
    int wrong = 0;
    for (int m = 0; m < FOLD_VALUES; m++) {
        for (int run = 0; run < runs; run++) {
            int v[FOLD_RUN];
            for (int i = 0, rest = run; i < FOLD_RUN; i++, rest /= FOLD_VALUES) v[i] = rest % FOLD_VALUES;
            for (int max = 0; max < 2; max++) {
                // One at a time, the variable first and the value first
                float first = f[m], flipped = f[m];
                double wide = d[m], wide_flipped = d[m];
                for (int i = 0; i < FOLD_RUN; i++) {
                    first = max ? purr_max_f(first, f[v[i]]) : purr_min_f(first, f[v[i]]);
                    flipped = max ? purr_max_f(f[v[i]], flipped) : purr_min_f(f[v[i]], flipped);
                    wide = max ? purr_max_d(wide, d[v[i]]) : purr_min_d(wide, d[v[i]]);
                    wide_flipped = max ? purr_max_d(d[v[i]], wide_flipped) : purr_min_d(d[v[i]], wide_flipped);
                }
                for (int split = 0; split <= FOLD_RUN; split++) {
                    float got = f[m], got_flipped = f[m];
                    double got_wide = d[m], got_wide_flipped = d[m];
                    for (int part = 0; part < 2; part++) {
                        float p = __builtin_nanf(""), q = __builtin_nanf("");
                        double pd = __builtin_nan(""), qd = __builtin_nan("");
                        bool set = false;
                        for (int i = part ? split : 0; i < (part ? FOLD_RUN : split); i++) {
                            p = max ? purr_max_f(p, f[v[i]]) : purr_min_f(p, f[v[i]]);
                            q = max ? purr_max_f(f[v[i]], q) : purr_min_f(f[v[i]], q);
                            pd = max ? purr_max_d(pd, d[v[i]]) : purr_min_d(pd, d[v[i]]);
                            qd = max ? purr_max_d(d[v[i]], qd) : purr_min_d(d[v[i]], qd);
                            set = true;
                        }
                        got = max ? purr_max_f(got, p) : purr_min_f(got, p);
                        got_wide = max ? purr_max_d(got_wide, pd) : purr_min_d(got_wide, pd);
                        if (set) {
                            got_flipped = max ? purr_max_f(q, got_flipped) : purr_min_f(q, got_flipped);
                            got_wide_flipped = max ? purr_max_d(qd, got_wide_flipped) : purr_min_d(qd, got_wide_flipped);
                        }
                    }
                    wrong += !same_f(got, first) + !same_f(got_flipped, flipped) + !same_d(got_wide, wide)
                           + !same_d(got_wide_flipped, wide_flipped);
                }
            }
        }
    }
    if (wrong) printf("    %d runs put together differ from one at a time\n", wrong);
    PURR_CHECK(wrong == 0);
}

PURR_TEST(math_special_values)
{
    const float inf = INFINITY;
    PURR_CHECK(isnan(purr_sin_f(NAN)));
    PURR_CHECK(isnan(purr_sin_f(inf)));
    PURR_CHECK(isnan(purr_cos_f(-inf)));
    PURR_CHECK(purr_sin_f(0.0f) == 0.0f);
    PURR_CHECK(purr_log_f(0.0f) == -inf);
    PURR_CHECK(isnan(purr_log_f(-1.0f)));
    PURR_CHECK(purr_log_f(inf) == inf);
    PURR_CHECK(purr_log2_f(1024.0f) == 10.0f);
    PURR_CHECK(purr_exp_f(0.0f) == 1.0f);
    PURR_CHECK(purr_exp_f(1000.0f) == inf);
    PURR_CHECK(purr_exp_f(-1000.0f) == 0.0f);
    PURR_CHECK(purr_exp2_f(10.0f) == 1024.0f);
    PURR_CHECK(isnan(purr_asin_f(1.5f)));
    PURR_CHECK(purr_atan2_f(0.0f, -1.0f) == PURR_PI_F);
    PURR_CHECK(purr_atan2_f(-0.0f, 1.0f) == 0.0f && signbit(purr_atan2_f(-0.0f, 1.0f)));
    PURR_CHECK(purr_atan2_f(1.0f, 0.0f) == PURR_PI_F / 2.0f);
    PURR_CHECK(purr_pow_f(NAN, 0.0f) == 1.0f);
    PURR_CHECK(purr_pow_f(1.0f, NAN) == 1.0f);
    PURR_CHECK(purr_pow_f(-2.0f, 3.0f) == -8.0f);
    PURR_CHECK(isnan(purr_pow_f(-2.0f, 0.5f)));
    PURR_CHECK(purr_pow_f(0.0f, -1.0f) == inf);
    PURR_CHECK(purr_pow_f(-0.0f, -1.0f) == -inf);
    PURR_CHECK(purr_pow_f(0.5f, inf) == 0.0f);
    PURR_CHECK(purr_pow_f(2.0f, -inf) == 0.0f);
    PURR_CHECK(purr_pow_f(-inf, 3.0f) == -inf);
}

PURR_TEST(math_mod)
{
    const float inf = __builtin_inff();
    PURR_CHECK(purr_mod_f(5.5f, 2.0f) == 1.5f);
    PURR_CHECK(purr_mod_f(-5.5f, 2.0f) == -1.5f);
    PURR_CHECK(purr_mod_f(5.5f, -2.0f) == 1.5f);
    PURR_CHECK(purr_mod_f(-4.0f, 2.0f) == 0.0f && signbit(purr_mod_f(-4.0f, 2.0f)));
    PURR_CHECK(purr_mod_f(1.0f, inf) == 1.0f);
    PURR_CHECK(isnan(purr_mod_f(1.0f, 0.0f)) && isnan(purr_mod_f(inf, 2.0f)) && isnan(purr_mod_f(NAN, 2.0f)) && isnan(purr_mod_f(1.0f, NAN)));
    // Every size of both, the smallest and the largest too: the same bits as fmod's, which is exact
    uint32_t seed = 1;
    int wrong = 0;
    for (int i = 0; i < 200000; i++) {
        float of[2];
        for (int k = 0; k < 2; k++) {
            seed = seed * 1664525u + 1013904223u;
            memcpy(&of[k], &seed, sizeof seed);
        }
        const float is = purr_mod_f(of[0], of[1]), want = fmodf(of[0], of[1]);
        if (isnan(want) ? !isnan(is) : memcmp(&is, &want, sizeof is) != 0) wrong++;
    }
    PURR_CHECK(wrong == 0);
}

PURR_TEST(math_mod_of_doubles)
{
    const double inf = __builtin_inf();
    PURR_CHECK(purr_mod_d(5.5, 2.0) == 1.5);
    PURR_CHECK(purr_mod_d(-5.5, 2.0) == -1.5);
    PURR_CHECK(purr_mod_d(-4.0, 2.0) == 0.0 && signbit(purr_mod_d(-4.0, 2.0)));
    PURR_CHECK(purr_mod_d(1.0, inf) == 1.0);
    PURR_CHECK(isnan(purr_mod_d(1.0, 0.0)) && isnan(purr_mod_d(inf, 2.0)) && isnan(purr_mod_d((double)NAN, 2.0)) && isnan(purr_mod_d(1.0, (double)NAN)));
    uint64_t seed = 1;
    int wrong = 0;
    for (int i = 0; i < 20000; i++) {
        double of[2];
        for (int k = 0; k < 2; k++) {
            seed = seed * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
            memcpy(&of[k], &seed, sizeof seed);
        }
        const double is = purr_mod_d(of[0], of[1]), want = fmod(of[0], of[1]);
        if (isnan(want) ? !isnan(is) : memcmp(&is, &want, sizeof is) != 0) wrong++;
    }
    PURR_CHECK(wrong == 0);
}

PURR_TEST(math_rounding)
{
    PURR_CHECK(purr_round_f(2.5f) == 2.0f);   // Ties to even
    PURR_CHECK(purr_round_f(3.5f) == 4.0f);
    PURR_CHECK(purr_round_f(-2.5f) == -2.0f);
    PURR_CHECK(purr_round_f(-0.3f) == 0.0f && signbit(purr_round_f(-0.3f)));
    PURR_CHECK(purr_floor_f(-0.5f) == -1.0f);
    PURR_CHECK(purr_floor_f(1.5f) == 1.0f);
    PURR_CHECK(purr_ceil_f(-0.5f) == 0.0f && signbit(purr_ceil_f(-0.5f)));
    PURR_CHECK(purr_ceil_f(1.2f) == 2.0f);
    PURR_CHECK(purr_trunc_f(-1.7f) == -1.0f);
    PURR_CHECK(purr_frac_f(-0.25f) == 0.75f);
    PURR_CHECK(purr_round_f(1e30f) == 1e30f);
    for (int i = 0; i < 100000; i++) {
        const float x = rnd(-1e6f, 1e6f);
        PURR_REQUIRE(purr_floor_f(x) == floorf(x));
        PURR_REQUIRE(purr_ceil_f(x) == ceilf(x));
        PURR_REQUIRE(purr_trunc_f(x) == truncf(x));
        PURR_REQUIRE(purr_round_f(x) == rintf(x));
    }
}

PURR_TEST(math_int_conversion_saturates)
{
    PURR_CHECK(purr_i_from_f(1.9f) == 1);
    PURR_CHECK(purr_i_from_f(-1.9f) == -1);
    PURR_CHECK(purr_i_from_f(1e20f) == INT32_MAX);
    PURR_CHECK(purr_i_from_f(-1e20f) == INT32_MIN);
    PURR_CHECK(purr_i_from_f(NAN) == 0);
    PURR_CHECK(purr_div_i(7, 0) == 0);
    PURR_CHECK(purr_div_i(INT32_MIN, -1) == INT32_MIN);
    PURR_CHECK(purr_abs_i(INT32_MIN) == INT32_MIN);
}

static bool near(const float a, const float b)
{
    return fabsf(a - b) <= 1e-5f * fmaxf(1.0f, fabsf(b));
}

static bool near3(const purr_float3 a, const purr_float3 b)
{
    return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z);
}

static bool near_q(const purr_quaternion a, const purr_quaternion b)
{
    // q and -q are the same rotation.
    const float d = fabsf(purr_dot_q(a, b));
    return near(d, 1.0f);
}

PURR_TEST(math_vectors)
{
    const purr_float3 v = purr_f3(3.0f, 4.0f, 12.0f);
    PURR_CHECK(purr_length_f3(v) == 13.0f);
    PURR_CHECK(near(purr_length_f3(purr_normalize_f3(v)), 1.0f));
    const purr_float3 c = purr_cross_f3(purr_f3(1, 0, 0), purr_f3(0, 1, 0));
    PURR_CHECK(c.x == 0.0f && c.y == 0.0f && c.z == 1.0f);
    const purr_float3 r = purr_reflect_f3(purr_f3(1, -1, 0), purr_f3(0, 1, 0));
    PURR_CHECK(r.x == 1.0f && r.y == 1.0f && r.z == 0.0f);
}

static bool same_bits(const void *a, const void *b, const size_t size)
{
    return memcmp(a, b, size) == 0;
}

PURR_TEST(math_normalize_gives_zero_for_what_has_no_direction)
{
    const purr_float2 none2 = purr_normalize_f2(purr_f2(0.0f, 0.0f));
    const purr_float3 none3 = purr_normalize_f3(purr_f3(0.0f, 0.0f, 0.0f));
    const purr_float4 none4 = purr_normalize_f4(purr_f4(0.0f, 0.0f, 0.0f, 0.0f));
    PURR_CHECK(same_bits(&none2, &(purr_float2){0.0f, 0.0f}, sizeof none2));
    PURR_CHECK(same_bits(&none3, &(purr_float3){0.0f, 0.0f, 0.0f}, sizeof none3));
    PURR_CHECK(same_bits(&none4, &(purr_float4){0.0f, 0.0f, 0.0f, 0.0f}, sizeof none4));

    // Too short: a length squared that's no normal float. The shortest that
    // still has one comes out at length 1.
    const purr_float3 tiny = purr_normalize_f3(purr_f3(1e-20f, 0.0f, 0.0f));
    PURR_CHECK(tiny.x == 0.0f && tiny.y == 0.0f && tiny.z == 0.0f);
    const purr_float3 denormal = purr_normalize_f3(purr_f3(0.0f, 0x1p-149f, 0.0f));
    PURR_CHECK(denormal.x == 0.0f && denormal.y == 0.0f && denormal.z == 0.0f);
    const purr_float3 small = purr_normalize_f3(purr_f3(0.0f, 0.0f, -2e-19f));
    PURR_CHECK(small.x == 0.0f && small.y == 0.0f && near(small.z, -1.0f));

    const purr_float3 nan = purr_normalize_f3(purr_f3(NAN, 1.0f, 0.0f));
    PURR_CHECK(nan.x == 0.0f && nan.y == 0.0f && nan.z == 0.0f);

    const purr_quaternion none = purr_normalize_q(purr_q(0.0f, 0.0f, 0.0f, 0.0f));
    const purr_quaternion identity = purr_identity_q();
    PURR_CHECK(same_bits(&none, &identity, sizeof none));
    const purr_quaternion blend = purr_nlerp_q(purr_q(0.0f, 0.0f, 0.0f, 0.0f), purr_q(0.0f, 0.0f, 0.0f, 0.0f), 0.5f);
    PURR_CHECK(same_bits(&blend, &identity, sizeof blend));
    PURR_CHECK(purr_angle_q(purr_q(0.0f, 0.0f, 0.0f, 0.0f), purr_axisangle_q(purr_f3(0, 1, 0), 1.0f)) == 0.0f);

    // Forward along up has no side to turn around: a whole rotation still
    // (math_lookrotation_without_a_side_turns_from_z_and_without_forward_is_identity)
    const purr_quaternion along = purr_lookrotation_q(purr_f3(0, 1, 0), purr_f3(0, 1, 0));
    PURR_CHECK(!isnan(along.value.x) && !isnan(along.value.y) && !isnan(along.value.z) && !isnan(along.value.w));
    PURR_CHECK(near(purr_dot_q(along, along), 1.0f));
}

PURR_TEST(math_normalize_is_the_reciprocal_square_root_times_the_vector)
{
    rng_state = 777;
    for (int i = 0; i < 100000; i++) {
        const float scale = i % 3 == 0 ? 1e-15f : i % 3 == 1 ? 1.0f : 1e15f;
        const float x = rnd(-1.0f, 1.0f) * scale;
        const float y = rnd(-1.0f, 1.0f) * scale;
        const float z = rnd(-1.0f, 1.0f) * scale;
        const float w = rnd(-1.0f, 1.0f) * scale;
        const purr_float2 v2 = purr_f2(x, y);
        const purr_float3 v3 = purr_f3(x, y, z);
        const purr_float4 v4 = purr_f4(x, y, z, w);
        const purr_float2 got2 = purr_normalize_f2(v2);
        const purr_float3 got3 = purr_normalize_f3(v3);
        const purr_float4 got4 = purr_normalize_f4(v4);
        const purr_quaternion got_q = purr_normalize_q((purr_quaternion){v4});
        const purr_float2 want2 = purr_mul_f2(purr_f2_splat(purr_rsqrt_f(purr_dot_f2(v2, v2))), v2);
        const purr_float3 want3 = purr_mul_f3(purr_f3_splat(purr_rsqrt_f(purr_dot_f3(v3, v3))), v3);
        const purr_float4 want4 = purr_mul_f4(purr_f4_splat(purr_rsqrt_f(purr_dot_f4(v4, v4))), v4);
        PURR_REQUIRE(same_bits(&got2, &want2, sizeof got2));
        PURR_REQUIRE(same_bits(&got3, &want3, sizeof got3));
        PURR_REQUIRE(same_bits(&got4, &want4, sizeof got4));
        PURR_REQUIRE(same_bits(&got_q.value, &want4, sizeof want4));
    }
}

PURR_TEST(math_quaternions)
{
    const float half_pi = PURR_PI_F / 2.0f;
    const purr_quaternion yaw = purr_axisangle_q(purr_f3(0, 1, 0), half_pi);
    PURR_CHECK(near3(purr_rotate_q(yaw, purr_f3(1, 0, 0)), purr_f3(0, 0, -1)));
    PURR_CHECK(near3(purr_forward_q(yaw), purr_f3(1, 0, 0)));

    PURR_CHECK(near_q(purr_euler_q(purr_f3(0, half_pi, 0)), yaw));
    PURR_CHECK(near_q(purr_mul_q(yaw, purr_inverse_q(yaw)), purr_identity_q()));

    const purr_quaternion a = purr_euler_q(purr_f3(0.3f, -1.2f, 0.7f));
    const purr_quaternion b = purr_euler_q(purr_f3(-0.9f, 0.4f, 2.1f));
    PURR_CHECK(near_q(purr_slerp_q(a, b, 0.0f), a));
    PURR_CHECK(near_q(purr_slerp_q(a, b, 1.0f), b));
    const float total = purr_angle_q(a, b);
    PURR_CHECK(near(purr_angle_q(a, purr_slerp_q(a, b, 0.5f)), total * 0.5f));

    PURR_CHECK(near_q(purr_q_from_f3x3(purr_f3x3_from_q(a)), a));
    PURR_CHECK(near_q(purr_q_from_f3x3(purr_f3x3_from_q(b)), b));

    const purr_float3 forward = purr_normalize_f3(purr_f3(1, 2, 3));
    PURR_CHECK(near3(purr_forward_q(purr_lookrotation_q(forward, purr_f3(0, 1, 0))), forward));
}

PURR_TEST(math_matrices)
{
    const purr_quaternion r = purr_euler_q(purr_f3(0.5f, 1.0f, -0.25f));
    const purr_float4x4 m = purr_trs_f4x4(purr_f3(1, 2, 3), r, purr_f3(2, 3, 4));

    const purr_float3 p = purr_f3(0.5f, -1.0f, 2.0f);
    const purr_float3 expected = purr_add_f3(purr_rotate_q(r, purr_mul_f3(p, purr_f3(2, 3, 4))), purr_f3(1, 2, 3));
    PURR_CHECK(near3(purr_transform_f4x4(m, p), expected));

    PURR_CHECK(near(purr_determinant_f4x4(m), 24.0f));

    const purr_float4x4 id = purr_mul_f4x4(purr_inverse_f4x4(m), m);
    const purr_float4x4 want = purr_identity_f4x4();
    const float *got_f = &id.c0.x;
    const float *want_f = &want.c0.x;
    for (int i = 0; i < 16; i++) PURR_CHECK(fabsf(got_f[i] - want_f[i]) < 1e-5f);

    const purr_float3x3 m3 = {{2, 1, 0}, {1, 3, 1}, {0, 1, 4}};
    const purr_float3x3 id3 = purr_mul_f3x3(m3, purr_inverse_f3x3(m3));
    PURR_CHECK(near3(id3.c0, purr_f3(1, 0, 0)) && near3(id3.c1, purr_f3(0, 1, 0)) && near3(id3.c2, purr_f3(0, 0, 1)));

    const purr_float2x2 m2 = {{4, 2}, {7, 6}};
    const purr_float2x2 id2 = purr_mul_f2x2(m2, purr_inverse_f2x2(m2));
    PURR_CHECK(near(id2.c0.x, 1) && near(id2.c0.y, 0) && near(id2.c1.x, 0) && near(id2.c1.y, 1));
}

PURR_TEST(math_fromto_rotation_handles_direction_lengths_and_half_turns)
{
    const purr_float3 from[] = {{2, 0, 0}, {0, -3, 0}, {1, 2, 3}, {1, 0, 0},
        {1, 0, 0}, {0x1p-149f, 0, 0}, {0x1.fffffep127f, 0x1.fffffep127f, 0}, {1, 0, 0}};
    const purr_float3 to[] = {{0, 4, 0}, {0, 0, 7}, {-1, -2, -3}, {-1, 0, 0},
        {-1, 1e-6f, 0}, {0, 0x1p-149f, 0}, {0, -0x1.fffffep127f, 0x1.fffffep127f}, {-1, 0x1p-126f, 0}};
    for (size_t i = 0; i < sizeof from / sizeof from[0]; i++) {
        const purr_quaternion q = purr_fromto_q(from[i], to[i]);
        PURR_CHECK(isfinite(q.value.x) && isfinite(q.value.y) && isfinite(q.value.z) && isfinite(q.value.w));
        PURR_CHECK(near(purr_dot_q(q, q), 1.0f) && q.value.w >= 0.0f);
        // Double-precision reference normalization is independent of the
        // implementation's scaling and stays finite for every float length.
        const double al = sqrt((double)from[i].x * from[i].x + (double)from[i].y * from[i].y + (double)from[i].z * from[i].z);
        const double bl = sqrt((double)to[i].x * to[i].x + (double)to[i].y * to[i].y + (double)to[i].z * to[i].z);
        const purr_float3 a = purr_f3((float)(from[i].x / al), (float)(from[i].y / al), (float)(from[i].z / al));
        const purr_float3 b = purr_f3((float)(to[i].x / bl), (float)(to[i].y / bl), (float)(to[i].z / bl));
        PURR_CHECK(near3(purr_rotate_q(q, a), b));
    }
    const purr_quaternion almost = purr_fromto_q(purr_f3(1, 0, 0), purr_f3(-1, 1e-6f, 0));
    PURR_CHECK(almost.value.w > 0.0f && fabsf(almost.value.w - 5e-7f) < 1e-12f);
    const purr_quaternion opposite = purr_fromto_q(purr_f3(1, 0, 0), purr_f3(-1, 0, 0));
    PURR_CHECK(opposite.value.z == 1.0f && opposite.value.w == 0.0f);
    const purr_quaternion identity = purr_identity_q();
    const purr_float3 invalid[] = {{0, 0, 0}, {NAN, 1, 0}, {0, INFINITY, 0}, {0, 0, -INFINITY}};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        const purr_quaternion a = purr_fromto_q(invalid[i], purr_f3(1, 0, 0));
        const purr_quaternion b = purr_fromto_q(purr_f3(0, 1, 0), invalid[i]);
        PURR_CHECK(same_bits(&a, &identity, sizeof a) && same_bits(&b, &identity, sizeof b));
    }
    rng_state = 20261018u;
    for (int i = 0; i < 10000; i++) {
        const float x = rnd(-1, 1);
        const float y = rnd(-1, 1);
        const float z = rnd(-1, 1);
        const float u = rnd(-1, 1);
        const float v = rnd(-1, 1);
        const float w = rnd(-1, 1);
        const purr_float3 a = purr_normalize_f3(purr_f3(x, y, z));
        const purr_float3 b = purr_normalize_f3(purr_f3(u, v, w));
        const purr_quaternion q = purr_fromto_q(a, b);
        PURR_REQUIRE(near3(purr_rotate_q(q, a), b));
        PURR_REQUIRE(near(purr_dot_q(q, q), 1.0f) && q.value.w >= 0.0f);
    }
}

// A direction of any finite length as a unit float3, through doubles so it
// doesn't share the implementation's rescaling.
static purr_float3 unit_ref(const purr_float3 v)
{
    const double length = sqrt((double)v.x * v.x + (double)v.y * v.y + (double)v.z * v.z);
    return purr_f3((float)(v.x / length), (float)(v.y / length), (float)(v.z / length));
}

// A look rotation's frame: +z is forward, +y is perpendicular to it on up's
// side and in the plane of the two, and the rotation is unit length.
static bool looks_along(const purr_quaternion q, const purr_float3 forward, const purr_float3 up, const float plane)
{
    if (!isfinite(q.value.x) || !isfinite(q.value.y) || !isfinite(q.value.z) || !isfinite(q.value.w)) return false;
    const purr_float3 f = unit_ref(forward), u = unit_ref(up);
    const purr_float3 z = purr_rotate_q(q, purr_f3(0, 0, 1)), y = purr_rotate_q(q, purr_f3(0, 1, 0));
    const purr_float3 across = unit_ref(purr_cross_f3(f, u));
    return near(purr_dot_q(q, q), 1.0f) && near3(z, f) && fabsf(purr_dot_f3(y, f)) <= 1e-5f
        && purr_dot_f3(y, u) > 0.0f && fabsf(purr_dot_f3(y, across)) <= plane;
}

PURR_TEST(math_lookrotation_takes_any_length_and_keeps_its_frame)
{
    // A bone's 0.29 m from shoulder to elbow, and lengths across the float range
    const purr_float3 forward[] = {{0.12f, -0.21f, 0.16f}, {0, 0, 5}, {-3, 0, 0}, {1e-30f, 2e-30f, -3e-30f},
        {0x1p-149f, 0, 0x1p-149f}, {0x1.fffffep127f, -0x1.fffffep127f, 0x1.fffffep127f}, {1, 2, 3}};
    const purr_float3 up[] = {{0, 1, 0}, {0, 0.25f, 0}, {0, 40, 0}, {0, 1e-20f, 1e-20f},
        {0, 0x1.fffffep127f, 0}, {0x1p-149f, 0x1p-149f, 0}, {0.3f, 0.2f, -0.1f}};
    for (size_t i = 0; i < sizeof forward / sizeof forward[0]; i++) {
        const purr_quaternion q = purr_lookrotation_q(forward[i], up[i]);
        PURR_CHECK(looks_along(q, forward[i], up[i], 1e-5f));
        // The same rotation as from unit lengths
        PURR_CHECK(near_q(q, purr_lookrotation_q(unit_ref(forward[i]), unit_ref(up[i]))));
    }
    // The case that found it: a stretched forward kept the matrix from being a rotation
    const purr_quaternion bone = purr_lookrotation_q(purr_f3(0.12f, -0.21f, 0.16f), purr_f3(0, 1, 0));
    PURR_CHECK(near(purr_length_f3(purr_rotate_q(bone, purr_f3(0, 0, 1))), 1.0f));

    rng_state = 20261022u;
    for (int i = 0; i < 10000; i++) {
        const float scale = i % 4 == 0 ? 1e-25f : i % 4 == 1 ? 0.29f : i % 4 == 2 ? 7.0f : 1e25f;
        const float x = rnd(-1, 1);
        const float y = rnd(-1, 1);
        const float z = rnd(-1, 1);
        const float a = rnd(-1, 1);
        const float b = rnd(-1, 1);
        const float c = rnd(-1, 1);
        const purr_float3 f = purr_f3(x * scale, y * scale, z * scale);
        const purr_float3 u = purr_f3(a / scale, b / scale, c / scale);
        const purr_float3 fn = unit_ref(f), un = unit_ref(u);
        if (purr_length_f3(purr_cross_f3(fn, un)) < 1e-2f) continue; // Up's roll is ill-conditioned there
        PURR_REQUIRE(looks_along(purr_lookrotation_q(f, u), f, u, 1e-4f));
    }

    // Nearly along up, but outside the fallback: still a whole frame along forward
    const purr_quaternion steep = purr_lookrotation_q(purr_f3(2e-5f, 1, 0), purr_f3(0, 1, 0));
    PURR_CHECK(near3(purr_rotate_q(steep, purr_f3(0, 0, 1)), unit_ref(purr_f3(2e-5f, 1, 0))));
    PURR_CHECK(fabsf(purr_dot_f3(purr_rotate_q(steep, purr_f3(0, 1, 0)), purr_f3(2e-5f, 1, 0))) <= 1e-5f);
    PURR_CHECK(near(purr_dot_q(steep, steep), 1.0f));
}

PURR_TEST(math_lookrotation_without_a_side_turns_from_z_and_without_forward_is_identity)
{
    const purr_quaternion identity = purr_identity_q();
    const purr_float3 invalid[] = {{0, 0, 0}, {NAN, 1, 0}, {0, INFINITY, 0}, {0, 0, -INFINITY}};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        const purr_quaternion a = purr_lookrotation_q(invalid[i], purr_f3(0, 1, 0));
        const purr_quaternion b = purr_lookrotation_q(invalid[i], invalid[i]);
        PURR_CHECK(same_bits(&a, &identity, sizeof a) && same_bits(&b, &identity, sizeof b));
    }

    // Straight up with up as up: Unity's (270, 0, 0), a quarter turn back about x
    const purr_quaternion along = purr_lookrotation_q(purr_f3(0, 1, 0), purr_f3(0, 1, 0));
    PURR_CHECK(near_q(along, purr_axisangle_q(purr_f3(1, 0, 0), -PURR_PI_F / 2.0f)));
    PURR_CHECK(near3(purr_rotate_q(along, purr_f3(0, 0, 1)), purr_f3(0, 1, 0)));
    PURR_CHECK(near3(purr_rotate_q(along, purr_f3(0, 1, 0)), purr_f3(0, 0, -1)));

    // An up with no side to it: along forward either way, at any length, a
    // hair off, zero or nonfinite. Each is FromToRotation from +z, bit for bit.
    const purr_float3 forward[] = {{0, 1, 0}, {0, -2, 0}, {1, 2, 3}, {0.5f, -1, 0.25f}, {0, 0, -1}, {0, 0, 4},
        {1, 2, 3}, {-1, 0, 0}, {1, 2, 3}, {0x1.fffffep127f, 0, 0}};
    const purr_float3 up[] = {{0, 1, 0}, {0, 3, 0}, {-2, -4, -6}, {1e-30f, -2e-30f, 0.5e-30f}, {0, 0, 1},
        {0, 1e-6f, 1}, {0, 0, 0}, {NAN, 1, 0}, {0, -INFINITY, 0}, {-1, 0, 0}};
    for (size_t i = 0; i < sizeof forward / sizeof forward[0]; i++) {
        const purr_quaternion q = purr_lookrotation_q(forward[i], up[i]);
        const purr_quaternion want = purr_fromto_q(purr_f3(0, 0, 1), forward[i]);
        PURR_CHECK(same_bits(&q, &want, sizeof q));
        PURR_CHECK(near(purr_dot_q(q, q), 1.0f));
        PURR_CHECK(near3(purr_rotate_q(q, purr_f3(0, 0, 1)), unit_ref(forward[i])));
    }
}

PURR_TEST(math_scale_matrix_preserves_axes_without_translation)
{
    const purr_float3 scale = {-2, 0, 3};
    const purr_float4x4 m = purr_scaling_f4x4(scale);
    const purr_float4x4 expected = {{-2, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 3, 0}, {0, 0, 0, 1}};
    PURR_CHECK(same_bits(&m, &expected, sizeof m));
    PURR_CHECK(near3(purr_transform_f4x4(m, purr_f3(4, 5, 6)), purr_f3(-8, 0, 18)));
    PURR_CHECK(near3(purr_rotate_f4x4(m, purr_f3(4, 5, 6)), purr_f3(-8, 0, 18)));
}

// xxHash32 as its spec writes it, byte by byte, for Math.Hash's versions to
// agree with.
static uint32_t xxh32_read(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint32_t xxh32(const void *data, const size_t size, const uint32_t seed)
{
    const uint8_t *p = data;
    const uint8_t *const end = p + size;
    uint32_t h;
    if (size >= 16) {
        uint32_t lanes[4] = {seed + PURR_XXH_P1 + PURR_XXH_P2, seed + PURR_XXH_P2, seed, seed - PURR_XXH_P1};
        for (; end - p >= 16; p += 16) {
            for (int i = 0; i < 4; i++) {
                lanes[i] = purr_xxh_rotl(lanes[i] + xxh32_read(p + 4 * i) * PURR_XXH_P2, 13) * PURR_XXH_P1;
            }
        }
        h = purr_xxh_rotl(lanes[0], 1) + purr_xxh_rotl(lanes[1], 7) + purr_xxh_rotl(lanes[2], 12)
          + purr_xxh_rotl(lanes[3], 18);
    } else {
        h = seed + PURR_XXH_P5;
    }
    h += (uint32_t)size;
    for (; end - p >= 4; p += 4) h = purr_xxh_rotl(h + xxh32_read(p) * PURR_XXH_P3, 17) * PURR_XXH_P4;
    for (; p < end; p++) h = purr_xxh_rotl(h + *p * PURR_XXH_P5, 11) * PURR_XXH_P1;
    h ^= h >> 15;
    h *= PURR_XXH_P2;
    h ^= h >> 13;
    h *= PURR_XXH_P3;
    h ^= h >> 16;
    return h;
}

// The value's bytes, little-endian whatever the machine's order.
static int32_t hash_reference(const int32_t *words, const int count)
{
    uint8_t bytes[16];
    for (int i = 0; i < count; i++) {
        const uint32_t u = (uint32_t)words[i];
        for (int b = 0; b < 4; b++) bytes[4 * i + b] = (uint8_t)(u >> (8 * b));
    }
    return (int32_t)(xxh32(bytes, (size_t)count * 4, 0) & 0x7FFFFFFFu);
}

PURR_TEST(math_hash_is_xxhash32)
{
    PURR_CHECK(xxh32("", 0, 0) == 0x02CC5D05u);
    PURR_CHECK(xxh32("abc", 3, 0) == 0x32D153FFu);
    const char *nobody = "Nobody inspects the spammish repetition";
    PURR_CHECK(xxh32(nobody, strlen(nobody), 0) == 0xE2293B2Fu);

    rng_state = 777;
    for (int i = 0; i < 1000; i++) {
        int32_t w[4];
        for (int k = 0; k < 4; k++) {
            rng_state = rng_state * 1664525u + 1013904223u;
            w[k] = (int32_t)rng_state;
        }
        PURR_CHECK(purr_hash_i(w[0]) == hash_reference(w, 1));
        PURR_CHECK(purr_hash_i2(purr_i2(w[0], w[1])) == hash_reference(w, 2));
        PURR_CHECK(purr_hash_i3(purr_i3(w[0], w[1], w[2])) == hash_reference(w, 3));
        PURR_CHECK(purr_hash_i4(purr_i4(w[0], w[1], w[2], w[3])) == hash_reference(w, 4));
    }
    PURR_CHECK(purr_hash_i(INT32_MIN) >= 0 && purr_hash_i(-1) >= 0);
}

PURR_TEST(math_hash_of_cells_has_no_stripes)
{
    int ones[8] = {0};
    int differ[8] = {0};
    const int size = 128;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            const int32_t h = purr_hash_i2(purr_i2(x, y));
            const int32_t right = purr_hash_i2(purr_i2(x + 1, y));
            for (int b = 0; b < 8; b++) {
                ones[b] += (h >> b) & 1;
                differ[b] += ((h ^ right) >> b) & 1;
            }
        }
    }
    const int half = size * size / 2;
    for (int b = 0; b < 8; b++) {
        PURR_CHECK(abs(ones[b] - half) < half / 20);
        PURR_CHECK(abs(differ[b] - half) < half / 20);
    }
}

PURR_TEST(math_noise_stays_in_its_range_and_is_smooth)
{
    rng_state = 4242;
    float most2 = 0.0f, most3 = 0.0f, most_s2 = 0.0f, most_s3 = 0.0f, most_c2 = 0.0f, most_c3 = 0.0f;
    for (int i = 0; i < 20000; i++) {
        const float x = rnd(-300.0f, 300.0f);
        const float y = rnd(-300.0f, 300.0f);
        const float z = rnd(-300.0f, 300.0f);
        const int32_t seed = (int32_t)(rng_state >> 3);
        const purr_float2 p2 = purr_f2(x, y);
        const purr_float3 p3 = purr_f3(x, y, z);
        const float n2 = purr_perlin_f2(p2, seed);
        const float n3 = purr_perlin_f3(p3, seed);
        const float s2 = purr_simplex_f2(p2, seed);
        const float s3 = purr_simplex_f3(p3, seed);
        const purr_float2 c2 = purr_cellular_f2(p2, seed);
        const purr_float2 c3 = purr_cellular_f3(p3, seed);
        PURR_CHECK(n2 >= -1.0f && n2 <= 1.0f);
        PURR_CHECK(n3 >= -1.000001f && n3 <= 1.000001f);
        PURR_CHECK(s2 >= -1.0f && s2 <= 1.0f);
        PURR_CHECK(s3 >= -1.0f && s3 <= 1.0f);
        PURR_CHECK(c2.x >= 0.0f && c2.x <= c2.y && c2.y <= 1.5f);
        PURR_CHECK(c3.x >= 0.0f && c3.x <= c3.y && c3.y <= 1.75f);
        if (fabsf(n2) > most2) most2 = fabsf(n2);
        if (fabsf(n3) > most3) most3 = fabsf(n3);
        if (fabsf(s2) > most_s2) most_s2 = fabsf(s2);
        if (fabsf(s3) > most_s3) most_s3 = fabsf(s3);
        if (c2.x > most_c2) most_c2 = c2.x;
        if (c3.x > most_c3) most_c3 = c3.x;
        PURR_CHECK(purr_perlin_f2(p2, seed) == n2 && purr_simplex_f3(p3, seed) == s3);
        PURR_CHECK(purr_cellular_f2(p2, seed).x == c2.x && purr_cellular_f3(p3, seed).y == c3.y);
        PURR_CHECK(purr_perlin_f2(p2, seed + 1) != n2 || purr_perlin_f3(p3, seed + 1) != n3);
        const purr_float2 q2 = purr_f2(x + 0.001f, y - 0.001f);
        const purr_float3 q3 = purr_f3(x + 0.001f, y - 0.001f, z + 0.001f);
        PURR_CHECK(fabsf(purr_perlin_f2(q2, seed) - n2) < 0.02f);
        PURR_CHECK(fabsf(purr_perlin_f3(q3, seed) - n3) < 0.02f);
        PURR_CHECK(fabsf(purr_simplex_f2(q2, seed) - s2) < 0.02f);
        PURR_CHECK(fabsf(purr_simplex_f3(q3, seed) - s3) < 0.02f);
        PURR_CHECK(fabsf(purr_cellular_f2(q2, seed).x - c2.x) < 0.01f);
        PURR_CHECK(fabsf(purr_cellular_f3(q3, seed).x - c3.x) < 0.01f);
    }
    PURR_CHECK(most2 > 0.7f && most3 > 0.7f && most_s2 > 0.7f && most_s3 > 0.6f);
    PURR_CHECK(most_c2 > 0.5f && most_c3 > 0.5f);
    for (int i = -50; i <= 50; i += 7) {
        PURR_CHECK(purr_perlin_f2(purr_f2((float)i, (float)(3 * i)), i) == 0.0f);
        PURR_CHECK(purr_perlin_f3(purr_f3((float)i, (float)(-i), 2.0f), i) == 0.0f);
    }
    // Cellular noise is 0 on a feature point: the nearest cell's own, which its hash places
    const int32_t h = purr_hash_i3(purr_i3(5, 7, 0));
    const purr_float2 feature = purr_f2(5.0f + (float)(h & 32767) * 0.000030518509f,
                                        7.0f + (float)((h >> 15) & 32767) * 0.000030518509f);
    PURR_CHECK(purr_cellular_f2(feature, 0).x < 0.0001f);
}

PURR_TEST(math_towards_angles_and_damp)
{
    PURR_CHECK(purr_movetowards_f(1.0f, 5.0f, 1.5f) == 2.5f && purr_movetowards_f(5.0f, 1.0f, 1.5f) == 3.5f);
    PURR_CHECK(purr_movetowards_f(1.0f, 2.0f, 3.0f) == 2.0f && purr_movetowards_f(2.0f, 2.0f, 0.0f) == 2.0f);
    PURR_CHECK(purr_movetowards_f(1.0f, 5.0f, -1.0f) == 0.0f);  // A step under 0 moves away, as Unity's
    PURR_CHECK(purr_movetowards_f(1.0f, 5.0f, NAN) == 5.0f && purr_movetowards_f(NAN, 5.0f, 1.0f) == 5.0f);
    const purr_float2 walked = purr_movetowards_f2(purr_f2(0.0f, 0.0f), purr_f2(3.0f, 4.0f), 2.5f);
    PURR_CHECK(fabsf(walked.x - 1.5f) < 0.000001f && fabsf(walked.y - 2.0f) < 0.000001f);
    const purr_float3 there = purr_movetowards_f3(purr_f3(1.0f, 2.0f, 3.0f), purr_f3(1.0f, 2.0f, 3.0f), 1.0f);
    PURR_CHECK(there.x == 1.0f && there.y == 2.0f && there.z == 3.0f); // Already there: no 0 / 0
    const purr_float3 past = purr_movetowards_f3(purr_f3(0.0f, 0.0f, 0.0f), purr_f3(0.0f, 0.0f, 2.0f), 9.0f);
    PURR_CHECK(past.z == 2.0f);

    PURR_CHECK(fabsf(purr_deltaangle_f(6.2f, 0.1f) - 0.1831853f) < 0.000002f);
    PURR_CHECK(fabsf(purr_deltaangle_f(0.1f, 6.2f) + 0.1831853f) < 0.000002f);
    PURR_CHECK(purr_deltaangle_f(1.0f, 1.0f) == 0.0f && fabsf(purr_deltaangle_f(0.0f, 1.0f + 5.0f * PURR_TAU_F) - 1.0f) < 0.00001f);
    PURR_CHECK(purr_deltaangle_f(NAN, 1.0f) == 0.0f && purr_deltaangle_f(0.0f, INFINITY) == 0.0f);
    for (int i = -2000; i <= 2000; i++) { // Over -PI and up to PI, and the same direction as the angle it was given
        const float angle = (float)i * 0.0137f;
        const float wrapped = purr_wrapangle_f(angle);
        PURR_CHECK(wrapped > -PURR_PI_F - 0.00001f && wrapped <= PURR_PI_F);
        PURR_CHECK(fabsf(purr_sin_f(wrapped) - purr_sin_f(angle)) < 0.0001f && fabsf(purr_cos_f(wrapped) - purr_cos_f(angle)) < 0.0001f);
    }
    PURR_CHECK(fabsf(purr_movetowardsangle_f(0.1f, 6.2f, 0.05f) - 0.05f) < 0.000001f); // The short way: down
    PURR_CHECK(fabsf(purr_wrapangle_f(purr_movetowardsangle_f(0.1f, 6.2f, 1.0f)) - purr_wrapangle_f(6.2f)) < 0.00001f);

    PURR_CHECK(purr_damp_f(2.0f, 10.0f, 0.0f, 1.0f) == 2.0f && purr_damp_f(2.0f, 10.0f, -3.0f, 1.0f) == 2.0f);
    PURR_CHECK(purr_damp_f(2.0f, 10.0f, NAN, 1.0f) == 2.0f && purr_damp_f(2.0f, 10.0f, 1000.0f, 1.0f) == 10.0f);
    // The same in one step as in many: that's what it's for
    float stepped = 0.0f;
    for (int i = 0; i < 100; i++) stepped = purr_damp_f(stepped, 8.0f, 3.0f, 0.01f);
    PURR_CHECK(fabsf(stepped - purr_damp_f(0.0f, 8.0f, 3.0f, 1.0f)) < 0.0001f);
    const purr_float3 eased = purr_damp_f3(purr_f3(0.0f, 0.0f, 0.0f), purr_f3(2.0f, 4.0f, 8.0f), 0.69314718f, 1.0f);
    PURR_CHECK(fabsf(eased.x - 1.0f) < 0.00001f && fabsf(eased.y - 2.0f) < 0.00001f && fabsf(eased.z - 4.0f) < 0.00001f);
    const purr_float2 slid = purr_damp_f2(purr_f2(1.0f, 1.0f), purr_f2(1.0f, 3.0f), 0.69314718f, 1.0f);
    PURR_CHECK(slid.x == 1.0f && fabsf(slid.y - 2.0f) < 0.00001f);
    const purr_float3 rgb = purr_color_rgb((purr_color){0.25f, 0.5f, 1.0f, 0.37f});
    PURR_CHECK(rgb.x == 0.25f && rgb.y == 0.5f && rgb.z == 1.0f);
}

PURR_TEST(math_srgb_transfer)
{
    PURR_CHECK(purr_tolinear_f(0.0f) == 0.0f);
    PURR_CHECK(fabsf(purr_tolinear_f(0.5f) - 0.21404114f) < 0.000001f);
    PURR_CHECK(fabsf(purr_todisplay_f(0.5f) - 0.73535698f) < 0.000001f);
    PURR_CHECK(purr_tolinear_f(NAN) == 0.0f);
    PURR_CHECK(purr_todisplay_f(-1.0f) == 0.0f);
    // Both ends exactly, of each function and of both: 1.055f * 1 - 0.055f alone is 0.99999994
    PURR_CHECK(purr_todisplay_f(1.0f) == 1.0f && purr_tolinear_f(1.0f) == 1.0f);
    PURR_CHECK(purr_todisplay_f(0.0f) == 0.0f && purr_todisplay_f(-0.0f) == 0.0f && purr_todisplay_f(NAN) == 0.0f);
    PURR_CHECK(purr_todisplay_f(INFINITY) == 1.0f && purr_todisplay_f(2.0f) == 1.0f && purr_tolinear_f(INFINITY) == 1.0f);
    PURR_CHECK(purr_todisplay_f(purr_tolinear_f(1.0f)) == 1.0f && purr_tolinear_f(purr_todisplay_f(1.0f)) == 1.0f);
    PURR_CHECK(purr_todisplay_f(purr_tolinear_f(0.0f)) == 0.0f);
    // ...and nothing under 1 passes it (the float under 1 may round to it)
    const float under = purr_f_from_bits(purr_f_bits(1.0f) - 1u);
    PURR_CHECK(purr_todisplay_f(under) <= 1.0f && purr_tolinear_f(under) <= 1.0f);
    PURR_CHECK(purr_todisplay_f(under) > 0.9999f && purr_tolinear_f(under) > 0.9999f);
    const purr_color white = purr_todisplay_c(purr_tolinear_c((purr_color){1.0f, 1.0f, 1.0f, 1.0f}));
    PURR_CHECK(white.r == 1.0f && white.g == 1.0f && white.b == 1.0f && white.a == 1.0f);
    for (int i = 0; i <= 255; i++) { // Every byte there and back is itself, and within two parts in a million as a float
        const float x = (float)i / 255.0f;
        PURR_CHECK(fabsf(purr_todisplay_f(purr_tolinear_f(x)) - x) < 0.000002f);
        PURR_CHECK((int)(purr_todisplay_f(purr_tolinear_f(x)) * 255.0f + 0.5f) == i);
        PURR_CHECK((int)(purr_tolinear_f(purr_todisplay_f(x)) * 255.0f + 0.5f) == i);
    }
    const purr_color c = purr_tolinear_c((purr_color){0.5f, 0.04045f, 1.0f, 0.37f});
    PURR_CHECK(c.a == 0.37f && c.r == purr_tolinear_f(0.5f) && c.b == 1.0f);
    const purr_float3 v = purr_todisplay_f3(purr_f3(0.0f, 0.5f, 1.0f));
    PURR_CHECK(v.x == 0.0f && v.y == purr_todisplay_f(0.5f) && v.z == 1.0f);
}

// The formula purr/transfer_bytes.h finds bytes of, written out: each test below holds its tables and functions
// to it.
static uint8_t display_byte_by_pow(const float light)
{
    return (uint8_t)(purr_todisplay_f(light) * 255.0f + 0.5f);
}

static uint8_t premultiplied_byte_by_pow(const float straight, const uint8_t alpha)
{
    return display_byte_by_pow(purr_tolinear_f(straight) * ((float)alpha / 255.0f));
}

// The tables were made by bisecting purr_pow_f's results, and the functions compared with the formula for every
// float from 0 to 1 (1,065,353,217 of them: no difference) when they were, 2026-11-14. Here,
// every entry is the first float of its byte, which is what makes the functions exact as long as the formula never
// goes down; a sweep, every byte under every alpha and both sides of every edge say the functions follow them.
PURR_TEST(math_transfer_bytes)
{
    for (uint32_t b = 1; b < 256u; b++) {
        const float display = purr_transfer_display_from[b], same = purr_transfer_same_from[b];
        PURR_CHECK(display_byte_by_pow(display) == b && premultiplied_byte_by_pow(same, 255) == b);
        const float before_display = purr_f_from_bits(purr_f_bits(display) - 1u), before_same = purr_f_from_bits(purr_f_bits(same) - 1u);
        PURR_CHECK(display_byte_by_pow(before_display) == b - 1u && premultiplied_byte_by_pow(before_same, 255) == b - 1u);
        PURR_CHECK(purr_transfer_display_from[b] > purr_transfer_display_from[b - 1u]);
        PURR_CHECK(purr_transfer_same_from[b] > purr_transfer_same_from[b - 1u]);
        // Either side of an edge, and the edge
        PURR_CHECK(purr_transfer_display_byte(display) == b && purr_transfer_display_byte(before_display) == b - 1u);
        PURR_CHECK(purr_transfer_premultiplied_byte(same, 255) == b && purr_transfer_premultiplied_byte(before_same, 255) == b - 1u);
    }
    PURR_CHECK(purr_transfer_display_from[1] >= purr_f_from_bits(0x39000000u)); // Nothing under the guesses is past byte 0
    for (uint32_t i = 0; i <= 416u; i++) {
        PURR_CHECK(purr_transfer_display_guess[i] == display_byte_by_pow(purr_f_from_bits(0x39000000u + (i << 18))));
    }
    // Every 4,099th float from 0 to 1, as a linear value and as an opaque, a nearly clear and a half-clear channel
    for (uint32_t bits = 0; bits <= 0x3F800000u; bits += 4099u) {
        const float x = purr_f_from_bits(bits);
        PURR_CHECK(purr_transfer_display_byte(x) == display_byte_by_pow(x));
        PURR_CHECK(purr_transfer_premultiplied_byte(x, 255) == premultiplied_byte_by_pow(x, 255));
        PURR_CHECK(purr_transfer_premultiplied_byte(x, 1) == premultiplied_byte_by_pow(x, 1));
        PURR_CHECK(purr_transfer_premultiplied_byte(x, 128) == premultiplied_byte_by_pow(x, 128));
    }
    purr_transfer_table table;
    purr_transfer_table_make(&table);
    for (int value = 0; value < 256; value++) { // What an 8-bit image holds: every byte under every alpha
        const float x = (float)value / 255.0f;
        PURR_CHECK(table.linear[value] == purr_tolinear_f(x));
        for (int alpha = 0; alpha < 256; alpha++) {
            PURR_CHECK(purr_transfer_premultiplied_byte(x, (uint8_t)alpha) == premultiplied_byte_by_pow(x, (uint8_t)alpha));
        }
    }
    // Out of range and no number, as the functions the formula is made of take them
    PURR_CHECK(purr_transfer_display_byte(-1.0f) == 0 && purr_transfer_display_byte(NAN) == 0 && purr_transfer_display_byte(7.0f) == 255);
    // -0, which saturating keeps: 0 under every alpha, not a byte read past the guesses
    PURR_CHECK(purr_transfer_display_byte(-0.0f) == 0 && purr_transfer_display_byte(-0x1p-140f) == 0);
    for (int alpha = 0; alpha < 256; alpha++) PURR_CHECK(purr_transfer_premultiplied_byte(-0.0f, (uint8_t)alpha) == 0);
    PURR_CHECK(purr_transfer_premultiplied_byte(NAN, 255) == 0 && purr_transfer_premultiplied_byte(9.0f, 255) == 255);
    PURR_CHECK(purr_transfer_premultiplied_byte(1.0f, 0) == 0 && purr_transfer_premultiplied_byte(INFINITY, 128) == premultiplied_byte_by_pow(1.0f, 128));
}
