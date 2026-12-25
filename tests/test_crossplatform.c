#include <inttypes.h>
#include <stdio.h>

#include "purr/math.h"
#include "purr/random.h"
#include "purr/text.h"
#include "purr_test.h"

// Cross-platform determinism. Each test hashes the exact bits of many results,
// and the hash must be the same on every platform: native x64, WebAssembly, and
// ARM64 later. A mismatch means some platform computes a different bit.
//
// If math code changes on purpose, the test prints the new hash. Update the
// expected value, then confirm the other platforms agree with it.

static uint64_t hash_bits(uint64_t h, const uint32_t bits)
{
    for (int i = 0; i < 4; i++) {
        h ^= (bits >> (8 * i)) & 0xFFu;
        h *= 0x100000001B3ull; // FNV-1a
    }
    return h;
}

// NaN payloads aren't portable (WebAssembly doesn't specify them), so every NaN
// hashes the same. NaN in simulation state is a bug anyway.
static uint64_t hash_float(const uint64_t h, const float x)
{
    return hash_bits(h, x != x ? 0x7FC00000u : purr_f_bits(x));
}

static uint64_t hash_int(const uint64_t h, const int32_t x)
{
    return hash_bits(h, (uint32_t)x);
}

static uint64_t hash_f3(const uint64_t h, const purr_float3 v)
{
    return hash_float(hash_float(hash_float(h, v.x), v.y), v.z);
}

static uint32_t rng;

static uint32_t next_bits(void)
{
    rng = rng * 1664525u + 1013904223u;
    return rng;
}

// Any float at all: every exponent, NaN and infinity included.
static float any_float(void)
{
    return purr_f_from_bits(next_bits());
}

// A typical game value, in [-128, 128).
static float game_float(void)
{
    return ((float)(next_bits() >> 8) - 8388608.0f) * 0x1p-16f;
}

// C leaves the order of a call's arguments unspecified (clang goes right to left
// on Windows, left to right on WebAssembly), so random inputs are always drawn
// into locals first, one statement at a time.
static purr_float3 game_f3(void)
{
    const float x = game_float();
    const float y = game_float();
    const float z = game_float();
    return purr_f3(x, y, z);
}

static void expect_hash(const char *what, const uint64_t got, const uint64_t want)
{
    if (got != want) printf("    %s: hash is 0x%016" PRIX64 ", expected 0x%016" PRIX64 "\n", what, got, want);
    PURR_CHECK(got == want);
}

#define SAMPLES 100000

PURR_TEST(crossplatform_transcendentals)
{
    typedef float (*unary)(float);
    static const unary functions[] = {
        purr_sin_f, purr_cos_f, purr_tan_f, purr_asin_f, purr_acos_f, purr_atan_f,
        purr_exp_f, purr_exp2_f, purr_log_f, purr_log2_f, purr_log10_f,
    };
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t f = 0; f < sizeof functions / sizeof functions[0]; f++) {
        rng = (uint32_t)f + 1;
        for (int i = 0; i < SAMPLES; i++) {
            h = hash_float(h, functions[f](any_float()));
            h = hash_float(h, functions[f](game_float()));
        }
    }
    rng = 100;
    for (int i = 0; i < SAMPLES; i++) {
        const float y1 = game_float();
        const float x1 = game_float();
        h = hash_float(h, purr_atan2_f(y1, x1));
        const float y2 = any_float();
        const float x2 = any_float();
        h = hash_float(h, purr_atan2_f(y2, x2));
        const float base = purr_abs_f(game_float());
        const float exponent = game_float() * 0.25f;
        h = hash_float(h, purr_pow_f(base, exponent));
        const float any_base = any_float();
        const float any_exponent = any_float();
        h = hash_float(h, purr_pow_f(any_base, any_exponent));
    }
    expect_hash("transcendentals", h, 0x03B04AA14C16B94Bull);
}

PURR_TEST(crossplatform_basic_operations)
{
    uint64_t h = 0xCBF29CE484222325ull;
    rng = 200;
    for (int i = 0; i < SAMPLES; i++) {
        const float a = any_float();
        const float b = game_float();
        h = hash_float(h, purr_sqrt_f(a));
        h = hash_float(h, purr_rsqrt_f(b));
        h = hash_float(h, purr_round_f(a));
        h = hash_float(h, purr_floor_f(b));
        h = hash_float(h, purr_ceil_f(a));
        h = hash_float(h, purr_frac_f(b));
        h = hash_float(h, purr_smoothstep_f(-1.0f, 1.0f, b));
        h = hash_int(h, purr_i_from_f(a));
        const int32_t x = (int32_t)next_bits();
        const int32_t y = (int32_t)next_bits() >> 20;
        h = hash_int(h, purr_div_i(x, y));
        h = hash_int(h, purr_mod_i(x, y));
        h = hash_int(h, purr_mul_i(x, y));
        h = hash_int(h, purr_shr_i(x, y));
        h = hash_int(h, purr_shl_i(x, y));
    }
    expect_hash("basic operations", h, 0x5A04D500E2C9D82Aull);
}

PURR_TEST(crossplatform_geometry)
{
    uint64_t h = 0xCBF29CE484222325ull;
    rng = 300;
    purr_quaternion q = purr_identity_q();
    for (int i = 0; i < SAMPLES; i++) {
        const purr_float3 v = game_f3();
        const purr_float3 w = game_f3();
        h = hash_f3(h, purr_normalize_f3(v));
        h = hash_f3(h, purr_cross_f3(v, w));
        h = hash_float(h, purr_length_f3(v));
        const purr_quaternion r = purr_euler_q(purr_mul_f3(v, purr_f3_splat(0.05f)));
        q = purr_normalize_q(purr_slerp_q(q, r, 0.3f));
        h = hash_f3(h, purr_rotate_q(q, w));
        const purr_float4x4 m = purr_trs_f4x4(v, q, purr_f3(1.5f, 1.0f, 0.5f));
        h = hash_f3(h, purr_transform_f4x4(purr_inverse_f4x4(m), w));
        h = hash_float(h, purr_determinant_f4x4(m));
    }
    expect_hash("geometry", h, 0xA244CB549F91E603ull);
}

// Direction rotations across the float range, and diagonal scale transforms.
PURR_TEST(crossplatform_direction_rotation_and_scale)
{
    uint64_t h = 0xCBF29CE484222325ull;
    rng = 20261018u;
    for (int i = 0; i < SAMPLES; i++) {
        const float x = any_float();
        const float y = any_float();
        const float z = any_float();
        const float u = any_float();
        const float v = any_float();
        const float w = any_float();
        const purr_float3 a = purr_f3(x, y, z);
        const purr_float3 b = i % 3 == 0 ? purr_neg_f3(a) : purr_f3(u, v, w);
        const purr_quaternion q = purr_fromto_q(a, b);
        PURR_REQUIRE(purr_is_finite_f(q.value.x) && purr_is_finite_f(q.value.y)
                     && purr_is_finite_f(q.value.z) && purr_is_finite_f(q.value.w));
        h = hash_float(hash_f3(h, purr_f3(q.value.x, q.value.y, q.value.z)), q.value.w);
        const purr_float3 scale = game_f3();
        const purr_float3 point = game_f3();
        h = hash_f3(h, purr_transform_f4x4(purr_scaling_f4x4(scale), point));
    }
    expect_hash("direction rotation and scale", h, 0xA40EAB68989DC773ull);
}

// Noise (noise.c): every function, at game-sized points and at any float,
// with seeds of every kind.
PURR_TEST(crossplatform_noise)
{
    uint64_t h = 0xCBF29CE484222325ull;
    rng = 400;
    for (int i = 0; i < SAMPLES; i++) {
        const purr_float3 v = game_f3();
        const int32_t seed = (int32_t)next_bits();
        h = hash_float(h, purr_perlin_f2(purr_f2(v.x, v.y), seed));
        h = hash_float(h, purr_perlin_f3(v, seed));
        h = hash_float(h, purr_simplex_f2(purr_f2(v.y, v.z), seed));
        h = hash_float(h, purr_simplex_f3(v, seed));
        const purr_float2 c2 = purr_cellular_f2(purr_f2(v.z, v.x), seed);
        const purr_float2 c3 = purr_cellular_f3(v, seed);
        h = hash_float(hash_float(h, c2.x), c2.y);
        h = hash_float(hash_float(h, c3.x), c3.y);
        const float a = any_float();
        const float b = any_float();
        h = hash_float(h, purr_perlin_f2(purr_f2(a, b), 0));
        h = hash_float(h, purr_simplex_f2(purr_f2(b, a), 0));
        h = hash_float(h, purr_cellular_f2(purr_f2(a, b), 0).x);
    }
    expect_hash("noise", h, 0xEDCBD182F357DC40ull);
}

// Random numbers (purr/random.h): the same sequence everywhere, from a seed,
// from a state of zero and from what the engine seeds, through every method.
PURR_TEST(crossplatform_random)
{
    uint64_t h = 0xCBF29CE484222325ull;
    purr_random seeded = purr_random_seeded(20261005);
    purr_random unseeded = {0};
    purr_random placed = purr_random_place(123456789u, 600u, (purr_entity){42u, 7u}, 513u);
    purr_random *const all[3] = {&seeded, &unseeded, &placed};
    for (int i = 0; i < SAMPLES; i++) {
        purr_random *r = all[i % 3];
        h = hash_int(h, purr_random_next_int(r));
        h = hash_int(h, purr_random_next_int_below(r, 1 + i % 1000));
        h = hash_int(h, purr_random_next_int_between(r, -i, i * 3 + 1));
        h = hash_float(h, purr_random_next_float(r));
        h = hash_float(h, purr_random_next_float_below(r, 0.001f * (float)(i + 1)));
        h = hash_float(h, purr_random_next_float_between(r, -100.0f, 0.37f * (float)i));
        h = hash_int(h, purr_random_next_bool(r) ? 1 : 0);
        const purr_float2 square = purr_random_next_float2(r);
        h = hash_float(hash_float(h, square.x), square.y);
        h = hash_f3(h, purr_random_next_float3_between(r, purr_f3(-1.0f, -2.0f, -3.0f), purr_f3(1.0f, 2.5f, 3.25f)));
        const purr_float2 flat = purr_random_next_float2_direction(r);
        h = hash_float(hash_float(h, flat.x), flat.y);
        h = hash_f3(h, purr_random_next_float3_direction(r));
        const purr_quaternion turn = purr_random_next_quaternion_rotation(r);
        h = hash_float(hash_float(hash_float(hash_float(h, turn.value.x), turn.value.y), turn.value.z), turn.value.w);
    }
    h = hash_bits(hash_bits(h, (uint32_t)seeded.state), (uint32_t)((uint64_t)seeded.state >> 32));
    h = hash_bits(hash_bits(h, (uint32_t)unseeded.state), (uint32_t)((uint64_t)unseeded.state >> 32));
    h = hash_bits(hash_bits(h, (uint32_t)placed.state), (uint32_t)((uint64_t)placed.state >> 32));
    expect_hash("random", h, 0xEA0690516561A349ull);
}

// Numbers out of text (purr_str_parse_float, which Json.Read reads floats with):
// the float each text is, and whether it's one at all. The texts are made from
// integers alone, so every platform reads the same ones: up to forty digits
// with a point anywhere among them and an exponent, which covers the floats
// under the smallest normal one, the ones past the biggest, and digits far
// past what decides a float. Then every float's own text, the shortest that
// reads back, which has to read back here as well.
PURR_TEST(crossplatform_numbers_from_text)
{
    uint64_t h = 0xCBF29CE484222325ull;
    rng = 20261011u;
    for (int i = 0; i < SAMPLES; i++) {
        char text[96];
        int n = 0;
        const uint32_t shape = next_bits();
        const int digits = 1 + (int)(next_bits() >> 8) % 40;
        const int point = (int)(next_bits() >> 8) % (digits + 2) - 1; // Before which digit the point goes: -1 for none
        if (shape & 1u) text[n++] = '-';
        for (int d = 0; d < digits; d++) {
            if (d == point) text[n++] = '.';
            text[n++] = (char)('0' + (next_bits() >> 8) % 10u);
        }
        if (shape & 6u) { // Three in four have an exponent, from -70 to 57
            const int exponent = (int)(next_bits() >> 8) % 128 - 70;
            text[n++] = shape & 8u ? 'E' : 'e';
            if (exponent < 0) text[n++] = '-';
            else if (shape & 16u) text[n++] = '+';
            const int size = exponent < 0 ? -exponent : exponent;
            if (size >= 10) text[n++] = (char)('0' + size / 10);
            text[n++] = (char)('0' + size % 10);
        }
        float value;
        const bool read = purr_str_parse_float((purr_str){text, n, n}, &value);
        h = hash_int(hash_float(h, value), read ? 1 : 0);
    }
    const uint64_t mark = purr_scratch_mark();
    int finite = 0;
    int back = 0;
    for (int i = 0; i < SAMPLES; i++) {
        const float x = any_float();
        if (x != x || x - x != 0.0f) continue; // NaN and the infinities have no number in text
        finite++;
        const purr_str shown = purr_str_add_float(PURR_STR_EMPTY, x, 0);
        float value;
        back += purr_str_parse_float(shown, &value) && purr_f_bits(value) == (purr_f_bits(x) == 0x80000000u ? 0u : purr_f_bits(x));
        for (int32_t k = 0; k < shown.bytes; k++) h = hash_bits(h, (uint8_t)shown.ptr[k]);
        h = hash_float(h, value);
        purr_scratch_reset(mark);
    }
    PURR_CHECK(back == finite);
    expect_hash("numbers from text", h, 0xF2921150CCFB2A4Dull);
}
