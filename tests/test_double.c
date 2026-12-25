#include <float.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/json.h"
#include "purr/math.h"
#include "purr_test.h"

PURR_TEST(double_conversions_and_rounding_are_defined_at_extremes)
{
    const double nan = purr_d_from_bits(UINT64_C(0x7FF8123456789ABC));
    const double infinity = purr_d_from_bits(UINT64_C(0x7FF0000000000000));
    PURR_CHECK(purr_i_from_d(nan) == 0 && purr_l_from_d(nan) == 0);
    PURR_CHECK(purr_i_from_d(infinity) == INT32_MAX && purr_l_from_d(-infinity) == INT64_MIN);
    PURR_CHECK(purr_i_from_d(2147483647.5) == INT32_MAX && purr_i_from_d(-2147483648.5) == INT32_MIN);
    PURR_CHECK(purr_l_from_d(0x1.fffffffffffffp+62) == INT64_MAX - 1023);
    PURR_CHECK(purr_l_from_d(0x1p+63) == INT64_MAX);
    PURR_CHECK(purr_l_from_d(-0x1.0000000000001p+63) == INT64_MIN);
    PURR_CHECK(purr_f_bits(purr_f_from_d(DBL_MAX)) == 0x7F800000u);
    PURR_CHECK(purr_f_bits(purr_f_from_d(-DBL_MAX)) == 0xFF800000u);
    PURR_CHECK(purr_f_bits(purr_f_from_d(0x1.fffffe8p+127)) == 0x7F7FFFFFu);
    PURR_CHECK(purr_f_bits(purr_f_from_d(0x1.ffffffp+127)) == 0x7F800000u);
    PURR_CHECK(purr_f_bits(purr_f_from_d(0x1p-150)) == 0);
    PURR_CHECK(purr_f_bits(purr_f_from_d(0x1.0000000000001p-150)) == 1);
    PURR_CHECK(purr_f_bits(purr_f_from_d(-0.0)) == 0x80000000u);
    PURR_CHECK(purr_f_bits(purr_f_from_d(nan)) == 0x7FC00000u);
    PURR_CHECK(purr_d_bits(purr_round_d(-0.5)) == UINT64_C(0x8000000000000000));
    PURR_CHECK(purr_round_d(0x1.0000000000001p+52) == 0x1.0000000000001p+52);
    PURR_CHECK(purr_trunc_d(-1.75) == -1 && purr_floor_d(-1.75) == -2 && purr_ceil_d(-1.75) == -1);
    PURR_CHECK(purr_abs_d(-DBL_MAX) == DBL_MAX && purr_sign_d(nan) == 0);
    PURR_CHECK(!purr_is_finite_d(nan) && !purr_is_finite_d(infinity) && purr_is_finite_d(DBL_MAX));
    PURR_CHECK(purr_clamp_d(nan, 2, 3) == 2 && purr_min_d(2, nan) == 2 && purr_max_d(nan, 3) == 3);
    PURR_CHECK(purr_normalize_d3(purr_d3_splat(0)).x == 0);
    PURR_CHECK(purr_normalize_d3(purr_d3(nan, 1, 2)).y == 0);
    PURR_CHECK(purr_normalize_d2(purr_d2(DBL_TRUE_MIN, 0)).x == 0);
}

static uint64_t next_bits(uint64_t *state)
{
    *state = *state * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
    return *state;
}

PURR_TEST(double_text_and_json_roundtrip_all_exponents_and_boundary_values)
{
    static const struct { const char *text; uint64_t bits; } cases[] = {
        {"0", 0}, {"-0", UINT64_C(0x8000000000000000)},
        {"0.1", UINT64_C(0x3FB999999999999A)},
        {"9007199254740993", UINT64_C(0x4340000000000000)},
        {"1.00000000000000011102230246251565404236316680908203125", UINT64_C(0x3FF0000000000000)},
        {"1.000000000000000111022302462515654042363166809082031251", UINT64_C(0x3FF0000000000001)},
        {"1.7976931348623157e308", UINT64_C(0x7FEFFFFFFFFFFFFF)},
        {"2.2250738585072014e-308", UINT64_C(0x0010000000000000)},
        {"2.225073858507201e-308", UINT64_C(0x000FFFFFFFFFFFFF)},
        {"5e-324", 1}, {"2e-324", 0}, {"3e-324", 1},
        {"-1e-999999999999999999999999999999", UINT64_C(0x8000000000000000)},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        double value;
        PURR_REQUIRE(purr_str_parse_double(purr_str_from_cstr(cases[i].text), &value));
        PURR_CHECK(purr_d_bits(value) == cases[i].bits);
    }
    static const char *const invalid[] = {"", "+1", " 1", "NaN", "Infinity", "1e309", "1e-", "1.2.3"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        double value = 123;
        PURR_CHECK(!purr_str_parse_double(purr_str_from_cstr(invalid[i]), &value) && value == 0);
    }
    uint64_t state = 17;
    for (uint64_t exponent = 0; exponent < 2047; exponent++) {
        for (uint64_t negative = 0; negative < 2; negative++) {
            const uint64_t bits = (negative << 63) | (exponent << 52)
                                | (next_bits(&state) & UINT64_C(0x000FFFFFFFFFFFFF));
            const double value = purr_d_from_bits(bits);
            const uint64_t mark = purr_scratch_mark();
            const purr_str text = purr_str_add_double(PURR_STR_EMPTY, value, 0);
            double parsed;
            PURR_REQUIRE(purr_str_parse_double(text, &parsed));
            PURR_CHECK(purr_d_bits(parsed) == bits);
            purr_json json;
            purr_json_begin(&json, purr_json_add_double(PURR_STR_EMPTY, value));
            PURR_REQUIRE(purr_json_double(&json, &parsed) && purr_json_end(&json));
            PURR_CHECK(purr_d_bits(parsed) == bits);
            purr_scratch_reset(mark);
        }
    }
    const uint64_t mark = purr_scratch_mark();
    // F rounds a double to its first 15 significant digits first, as Unity's C# writes it (.NET 8 writes all 309)
    PURR_CHECK(purr_str_eq(purr_str_add_double(PURR_STR_EMPTY, DBL_MAX, ('F' << 8) | 17),
                          purr_str_from_cstr("179769313486232000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000.00000000000000000")));
    PURR_CHECK(purr_str_eq(purr_json_add_double(PURR_STR_EMPTY, -0.0), purr_str_from_cstr("-0")));
    PURR_CHECK(purr_str_eq(purr_json_add_double(PURR_STR_EMPTY, purr_d_from_bits(UINT64_C(0x7FF0000000000000))),
                          purr_str_from_cstr("null")));
    purr_scratch_reset(mark);
}

static uint64_t hash_double(uint64_t hash, const double value)
{
    const uint64_t bits = value != value ? UINT64_C(0x7FF8000000000000) : purr_d_bits(value);
    for (unsigned i = 0; i < 8; i++) hash = (hash ^ ((bits >> (8 * i)) & 255u)) * UINT64_C(0x100000001B3);
    return hash;
}

PURR_TEST(crossplatform_double_arithmetic_geometry_and_text)
{
    uint64_t state = 123, hash = UINT64_C(0xCBF29CE484222325);
    for (int i = 0; i < 10000; i++) {
        const double a = purr_d_from_bits(next_bits(&state));
        const double b = purr_d_from_bits(next_bits(&state));
        hash = hash_double(hash, purr_add_d(a, b));
        hash = hash_double(hash, purr_mul_d(a, b));
        hash = hash_double(hash, purr_div_d(a, b));
        hash = hash_double(hash, purr_sqrt_d(purr_abs_d(a)));
        hash = hash_double(hash, purr_round_d(a));
        hash = hash_double(hash, purr_i_from_d(a));
        hash = hash_double(hash, purr_f_from_d(a));
        const double x = (double)(int32_t)(uint32_t)next_bits(&state) * 0x1p-20;
        const double y = (double)(int32_t)(uint32_t)next_bits(&state) * 0x1p-20;
        const double z = (double)(int32_t)(uint32_t)next_bits(&state) * 0x1p-20;
        const purr_double3 v = purr_d3(x, y, z);
        const purr_double3 n = purr_normalize_d3(v);
        hash = hash_double(hash, purr_length_d3(v));
        hash = hash_double(hash, n.x);
        hash = hash_double(hash, n.y);
        hash = hash_double(hash, n.z);
        hash = hash_double(hash, purr_hash_d3(v));
        if (i % 19 == 0 && purr_is_finite_d(a)) {
            const uint64_t mark = purr_scratch_mark();
            const purr_str text = purr_str_add_double(PURR_STR_EMPTY, a, 0);
            for (int k = 0; k < text.bytes; k++) hash = (hash ^ (uint8_t)text.ptr[k]) * UINT64_C(0x100000001B3);
            double value;
            PURR_REQUIRE(purr_str_parse_double(text, &value));
            hash = hash_double(hash, value);
            purr_scratch_reset(mark);
        }
    }
    printf("    double hash: %016" PRIX64 "\n", hash);
    PURR_CHECK(hash == UINT64_C(0x8D8432D419DF4D83));
}

PURR_TEST(double_parser_handles_a_long_subnormal_halfway_value)
{
    static const char halfway[] =
        "0.00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "0000000000000000000000000247032822920623272088284396434110686182529901307162382212792841250337753635"
        "1043759326499181808179961898982823477228588654633283551779698981993873980053909390631503565951557022"
        "6392290858392449105184435931802849936536152500319370457678249219365623669863658480757001585769269903"
        "7063119282795585513329278343384093519780155312465972635795746227664652728272200563740064854999770965"
        "9947045402082816622623785739345073633900796776193057750674017632467360096895134053553745851666113422"
        "3766678604162159680461914467291840300530057530849048765391711386591646239524912623653881879636239373"
        "2804238910186723484976682350898633885879256283027559956575244555072551893136908362547791869486679949"
        "68324049705821028513185451396213837722826145437693412532098591327667236328125";
    double value;
    PURR_REQUIRE(purr_str_parse_double(purr_str_from_cstr(halfway), &value));
    PURR_CHECK(purr_d_bits(value) == 0); // Exactly halfway rounds to even zero.
    char above[2200], below[2200];
    const size_t count = sizeof halfway - 1;
    memcpy(above, halfway, count);
    memset(above + count, '0', sizeof above - count - 2);
    above[sizeof above - 2] = '1';
    above[sizeof above - 1] = 0;
    PURR_REQUIRE(purr_str_parse_double(purr_str_from_cstr(above), &value));
    PURR_CHECK(purr_d_bits(value) == 1);
    memcpy(below, halfway, count);
    below[count - 1]--;
    memset(below + count, '9', sizeof below - count - 1);
    below[sizeof below - 1] = 0;
    PURR_REQUIRE(purr_str_parse_double(purr_str_from_cstr(below), &value));
    PURR_CHECK(purr_d_bits(value) == 0);
}
