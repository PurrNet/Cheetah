#include <float.h>
#include <stdlib.h>
#include <string.h>

#include "purr/text.h"
#include "purr_test.h"

static bool is(const purr_str s, const char *expected)
{
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

static purr_str f(const float v, const int32_t format)
{
    return purr_str_add_float(PURR_STR_EMPTY, v, format);
}

static purr_str i(const int32_t v, const int32_t format)
{
    return purr_str_add_int(PURR_STR_EMPTY, v, format);
}

PURR_TEST(text_floats_shortest)
{
    const uint64_t mark = purr_scratch_mark();
    PURR_CHECK(is(f(0.0f, 0), "0"));
    PURR_CHECK(is(f(-0.0f, 0), "0"));
    PURR_CHECK(is(f(1.0f, 0), "1"));
    PURR_CHECK(is(f(0.1f, 0), "0.1"));
    PURR_CHECK(is(f(0.3f, 0), "0.3"));
    PURR_CHECK(is(f(-2.5f, 0), "-2.5"));
    PURR_CHECK(is(f(100.0f, 0), "100"));
    PURR_CHECK(is(f(3.14159265f, 0), "3.1415927"));
    PURR_CHECK(is(f(123456789.0f, 0), "123456790"));
    PURR_CHECK(is(f(16777216.0f, 0), "16777216"));
    PURR_CHECK(is(f(1e-6f, 0), "0.000001"));
    PURR_CHECK(is(f(1e-7f, 0), "1E-7"));
    PURR_CHECK(is(f(1e20f, 0), "100000000000000000000"));
    PURR_CHECK(is(f(1e21f, 0), "1E+21"));
    PURR_CHECK(is(f(FLT_MAX, 0), "3.4028235E+38"));
    PURR_CHECK(is(f(FLT_MIN, 0), "1.1754944E-38"));
    PURR_CHECK(is(f(1.4e-45f, 0), "1E-45"));
    PURR_CHECK(is(f(0.2f + 0.1f, 0), "0.3"));
    purr_scratch_reset(mark);
}

PURR_TEST(text_floats_read_back)
{
    // Every text reads back as the same float: a sweep over exponents and mantissas.
    const uint64_t mark = purr_scratch_mark();
    for (uint32_t bits = 1u; bits < 0x7F800000u; bits += 0x00F0F0F1u) {
        float v;
        memcpy(&v, &bits, sizeof v);
        const purr_str s = f(v, 0);
        char text[64];
        memcpy(text, s.ptr, (size_t)s.bytes);
        text[s.bytes] = '\0';
        const float back = strtof(text, NULL);
        PURR_CHECK(memcmp(&back, &v, sizeof v) == 0);
        purr_scratch_reset(mark);
    }
}

PURR_TEST(text_floats_fixed)
{
    const uint64_t mark = purr_scratch_mark();
    const int32_t f2 = PURR_FORMAT('F', 2);
    PURR_CHECK(is(f(1.5f, f2), "1.50"));
    PURR_CHECK(is(f(2.675f, f2), "2.68")); // 2.67499995... as a float, whose first 7 digits are 2.675000
    PURR_CHECK(is(f(0.125f, f2), "0.13"));  // An exact half goes away from zero
    PURR_CHECK(is(f(-0.125f, f2), "-0.13"));
    PURR_CHECK(is(f(-0.001f, f2), "0.00"));
    PURR_CHECK(is(f(1234.5f, PURR_FORMAT('F', 0)), "1235"));
    PURR_CHECK(is(f(0.5f, PURR_FORMAT('F', 3)), "0.500"));
    PURR_CHECK(is(f(1e10f, PURR_FORMAT('F', 1)), "10000000000.0"));
    PURR_CHECK(is(f(1.0f / 3.0f, PURR_FORMAT('F', 9)), "0.333333300")); // A float's first 7 digits, then zeros
    purr_scratch_reset(mark);
}

PURR_TEST(text_ints)
{
    const uint64_t mark = purr_scratch_mark();
    PURR_CHECK(is(i(0, 0), "0"));
    PURR_CHECK(is(i(-42, 0), "-42"));
    PURR_CHECK(is(i(INT32_MIN, 0), "-2147483648"));
    PURR_CHECK(is(i(42, PURR_FORMAT('D', 5)), "00042"));
    PURR_CHECK(is(i(-42, PURR_FORMAT('D', 5)), "-00042"));
    PURR_CHECK(is(i(255, PURR_FORMAT('X', 0)), "FF"));
    PURR_CHECK(is(i(255, PURR_FORMAT('x', 4)), "00ff"));
    PURR_CHECK(is(i(-1, PURR_FORMAT('X', 0)), "FFFFFFFF"));
    PURR_CHECK(is(i(5, PURR_FORMAT('F', 2)), "5.00"));
    // N, P and a pattern, as Unity writes them
    PURR_CHECK(is(i(1234567, PURR_FORMAT('N', 0)), "1,234,567"));
    PURR_CHECK(is(i(-1000, PURR_FORMAT('N', 2)), "-1,000.00"));
    PURR_CHECK(is(i(1234567, PURR_FORMAT('P', 1)), "123,456,700.0 %"));
    PURR_CHECK(is(i(-5, PURR_FORMAT('P', 0)), "-500 %"));
    PURR_CHECK(is(i(1234567, PURR_PATTERN(1, 1, 0, 0, 1)), "1,235"));  // #,##0, divides by a thousand
    PURR_CHECK(is(i(-1000, PURR_PATTERN(1, 0, 0, 0, 1)), "-1"));       // 0,
    PURR_CHECK(is(i(-5, PURR_PATTERN(1, 1, 0, 0, 1)), "0"));           // #,##0, of -5 is 0, with no '-'
    PURR_CHECK(is(i(-5, PURR_PATTERN(1, 0, 2, 2, 0)), "-5.00"));       // 0.00
    const purr_str most = purr_str_add_long(PURR_STR_EMPTY, INT64_MIN, PURR_FORMAT('P', 0));
    PURR_CHECK(is(most, "-922,337,203,685,477,580,800 %"));
    PURR_CHECK(is(purr_str_add_long(PURR_STR_EMPTY, INT64_MAX, PURR_PATTERN(1, 0, 0, 0, 2)), "9223372036855")); // 0,,
    purr_scratch_reset(mark);
}

// What Unity 6000.0.85f2's C# writes: each value by its bits and each format as C# has it,
// probed in Unity's batch mode with the invariant culture, and .NET 8.0.34's text in a comment where it differs.
// Unity takes a number's first 15 significant digits (7 of a float's), a half up, and rounds those a half away from
// zero to the format's places; what rounds to 0 has no '-'. The runtime matched Unity on 1,791,705 values and formats
static const struct {
    char kind;     // 'd' a double, 'f' a float
    uint64_t bits; // Its bits
    const char *format, *unity;
} as_unity[] = {
    {'d', 0x3FC0000000000000ull, "F2",
     "0.13"}, // .NET 8: 0.12
    {'d', 0x3FC0000000000000ull, "N2",
     "0.13"}, // .NET 8: 0.12
    {'d', 0x3FC0000000000000ull, "P0",
     "13 %"}, // .NET 8: 12 %
    {'d', 0x3FC0000000000000ull, "0.00",
     "0.13"},
    {'d', 0x4004000000000000ull, "F0",
     "3"}, // .NET 8: 2
    {'d', 0x4004000000000000ull, "N0",
     "3"}, // .NET 8: 2
    {'d', 0x3FE0000000000000ull, "F0",
     "1"}, // .NET 8: 0
    {'d', 0xBFF8000000000000ull, "F0",
     "-2"},
    {'d', 0x40934A0000000000ull, "N0",
     "1,235"}, // .NET 8: 1,234
    {'d', 0x40934A0000000000ull, "#,##0.00",
     "1,234.50"},
    {'f', 0x3E000000u, "F2",
     "0.13"}, // .NET 8: 0.12
    {'d', 0x3FF0147AE147AE14ull, "F2",
     "1.01"}, // .NET 8: 1.00
    {'d', 0x3FF0147AE147AE14ull, "P0",
     "101 %"}, // .NET 8: 100 %
    {'d', 0x4005666666666666ull, "F2",
     "2.68"}, // .NET 8: 2.67
    {'d', 0x4023FD70A3D70A3Dull, "F2",
     "10.00"}, // .NET 8: 9.99
    {'d', 0x4023FD70A3D70A3Dull, "0.00",
     "10.00"},
    {'d', 0x4341C37937E08001ull, "F0",
     "10000000000000000"}, // .NET 8: 10000000000000002
    {'d', 0x4341C37937E08001ull, "N0",
     "10,000,000,000,000,000"}, // .NET 8: 10,000,000,000,000,002
    {'d', 0x42DC12218377DE20ull, "F0",
     "123456789012345"}, // .NET 8: 123456789012344
    {'d', 0x42DC12218377DE20ull, "0",
     "123456789012345"}, // .NET 8: 123456789012344
    {'d', 0x419D6F3454800000ull, "F2",
     "123456789.13"}, // .NET 8: 123456789.12
    {'d', 0x3FD3333333333334ull, "F2",
     "0.30"},
    {'d', 0x3FD3333333333334ull, "0.0",
     "0.3"},
    {'f', 0x4996B424u, "F0",
     "1234565"}, // .NET 8: 1234564
    {'f', 0x4996B424u, "0",
     "1234565"}, // .NET 8: 1234564
    {'f', 0x411FEB85u, "F2",
     "10.00"}, // .NET 8: 9.99
    {'f', 0x3F80A3D7u, "F2",
     "1.01"}, // .NET 8: 1.00
    {'f', 0x4B800000u, "F0",
     "16777220"}, // .NET 8: 16777216
    {'f', 0x4B800000u, "0",
     "16777220"},
    {'f', 0x4B800000u, "#,##0",
     "16,777,220"},
    {'d', 0xBF50624DD2F1A9FCull, "F2",
     "0.00"}, // .NET 8: -0.00
    {'d', 0xBF50624DD2F1A9FCull, "F3",
     "-0.001"},
    {'d', 0xBF50624DD2F1A9FCull, "N2",
     "0.00"}, // .NET 8: -0.00
    {'d', 0xBF50624DD2F1A9FCull, "P0",
     "0 %"}, // .NET 8: -0 %
    {'d', 0xBF50624DD2F1A9FCull, "0.00",
     "0.00"}, // .NET 8: -0.00
    {'d', 0xBF50624DD2F1A9FCull, "0",
     "0"}, // .NET 8: -0
    {'d', 0xBF50624DD2F1A9FCull, "#.##",
     ""},
    {'d', 0xBF50624DD2F1A9FCull, "00.000",
     "-00.001"},
    {'d', 0xBFC0000000000000ull, "F0",
     "0"}, // .NET 8: -0
    {'d', 0xBFC0000000000000ull, "F2",
     "-0.13"}, // .NET 8: -0.12
    {'d', 0xBFC0000000000000ull, "0.#",
     "-0.1"},
    {'d', 0x8000000000000000ull, "F2",
     "0.00"}, // .NET 8: -0.00
    {'d', 0x8000000000000000ull, "0.00",
     "0.00"}, // .NET 8: -0.00
    {'f', 0xBA83126Fu, "F2",
     "0.00"}, // .NET 8: -0.00
    {'f', 0xBA83126Fu, "0.00",
     "0.00"}, // .NET 8: -0.00
    {'d', 0xFFF8000000000000ull, "F2",
     "NaN"},
    {'d', 0xFFF8000000000000ull, "N2",
     "NaN"},
    {'d', 0xFFF8000000000000ull, "0.00",
     "NaN"},
    {'d', 0xFFF8000000000000ull, "#.##",
     "NaN"},
    {'d', 0x7FF0000000000000ull, "F2",
     "Infinity"},
    {'d', 0x7FF0000000000000ull, "P1",
     "Infinity"},
    {'d', 0x7FF0000000000000ull, "#,##0.###",
     "Infinity"},
    {'d', 0xFFF0000000000000ull, "F2",
     "-Infinity"},
    {'d', 0xFFF0000000000000ull, "00.000",
     "-Infinity"},
    {'d', 0x7FEFFFFFFFFFFFFFull, "F2",
     "179769313486232000000000000000000000000000000000000000000000000000000000000000000000000000000000"
     "000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
     "000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
     "000000000000000000000.00"}, // .NET 8: 1797693134862315708145274237317043567980...
    {'d', 0x7FEFFFFFFFFFFFFFull, "N2",
     "179,769,313,486,232,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,"
     "000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,"
     "000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,"
     "000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,"
     "000,000,000,000,000,000,000.00"}, // .NET 8: 179,769,313,486,231,570,814,527,423,731,...
    {'d', 0x7FEFFFFFFFFFFFFFull, "#,##0.###",
     "179,769,313,486,232,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,"
     "000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,"
     "000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,"
     "000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,000,"
     "000,000,000,000,000,000,000"},
    {'d', 0xFFEFFFFFFFFFFFFFull, "F17",
     "-17976931348623200000000000000000000000000000000000000000000000000000000000000000000000000000000"
     "000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
     "000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
     "0000000000000000000000.00000000000000000"}, // .NET 8: -179769313486231570814527423731704356798...
    {'d', 0x0000000000000001ull, "F2",
     "0.00"},
    {'d', 0x0000000000000001ull, "F17",
     "0.00000000000000000"},
    {'d', 0x0000000000000001ull, "P1",
     "0.0 %"},
    {'d', 0x0000000000000001ull, "#.##",
     ""},
    {'d', 0x0000000000000001ull, "0",
     "0"},
    {'d', 0x0010000000000000ull, "F17",
     "0.00000000000000000"},
    {'d', 0x0000287F992B93F8ull, "F17",
     "0.00000000000000000"},
    {'d', 0x0000287F992B93F8ull, "00.000",
     "00.000"},
    {'f', 0x7F800000u, "F2",
     "Infinity"},
    {'f', 0xFF800000u, "N2",
     "-Infinity"},
    {'f', 0x7F7FFFFFu, "F2",
     "340282300000000000000000000000000000000.00"}, // .NET 8: 340282346638528859811704183484516925440.00
    {'f', 0x7F7FFFFFu, "N2",
     "340,282,300,000,000,000,000,000,000,000,000,000,000.00"}, // .NET 8: 340,282,346,638,528,859,811,704,183,484,...
    {'f', 0x7F7FFFFFu, "P1",
     "34,028,230,000,000,000,000,000,000,000,000,000,000,000.0 %"}, // .NET 8: 34,028,234,663,852,885,981,170,418,3...
    {'f', 0x7F7FFFFFu, "#,##0.###",
     "340,282,300,000,000,000,000,000,000,000,000,000,000"},
    {'f', 0x00000001u, "F2",
     "0.00"},
    {'f', 0x00000001u, "0.00",
     "0.00"},
    {'f', 0x00800000u, "F17",
     "0.00000000000000000"},
};

// A format as C# writes it, as purrc reads it (text_format and text_pattern in compiler/src/check.c)
static int32_t format_of(const char *format)
{
    const char letter = (char)(format[0] & ~0x20);
    if (letter == 'F' || letter == 'N' || letter == 'P') return PURR_FORMAT(format[0], atoi(format + 1));
    int digits = 0, point = -1, first = -1, last = 0, comma = -1, commas = 0, grouped = 0;
    for (const char *c = format; *c; c++) {
        if (*c == '0' || *c == '#') {
            if (*c == '0' && first < 0) first = digits;
            digits++;
            if (*c == '0') last = digits;
        } else if (*c == '.') {
            if (point < 0) point = digits;
        } else if (*c == ',' && digits > 0 && point < 0) {
            if (comma == digits) {
                commas++;
                continue;
            }
            if (comma >= 0) grouped = 1;
            comma = digits;
            commas = 1;
        }
    }
    if (point < 0) point = digits;
    const int thousands = comma >= 0 && comma == point ? commas : 0;
    if (comma >= 0 && comma != point) grouped = 1;
    return PURR_PATTERN(first >= 0 && first < point ? point - first : 0, grouped, last > point ? last - point : 0,
                        digits - point, thousands);
}

PURR_TEST(text_formats_as_unity_writes_them)
{
    const uint64_t mark = purr_scratch_mark();
    for (size_t k = 0; k < sizeof as_unity / sizeof as_unity[0]; k++) {
        const int32_t format = format_of(as_unity[k].format);
        purr_str got;
        if (as_unity[k].kind == 'd') {
            double v;
            memcpy(&v, &as_unity[k].bits, sizeof v);
            got = purr_str_add_double(PURR_STR_EMPTY, v, format);
        } else {
            const uint32_t bits = (uint32_t)as_unity[k].bits;
            float v;
            memcpy(&v, &bits, sizeof v);
            got = f(v, format);
        }
        PURR_CHECK(is(got, as_unity[k].unity));
        purr_scratch_reset(mark);
    }
    // Every NaN is "NaN", whatever its sign and payload, by every format (Unity writes "NaN" for the two it was
    // probed with, a double's default and a float's): text of a NaN is the same bytes on every machine
    const uint64_t nans[] = {0x7FF8000000000000ull, 0xFFF8000000000000ull, 0x7FF0000000000001ull, 0xFFFFFFFFFFFFFFFFull};
    const uint32_t float_nans[] = {0x7FC00000u, 0xFFC00000u, 0x7F800001u, 0xFFFFFFFFu};
    const int32_t formats[] = {0, PURR_FORMAT('F', 2), PURR_FORMAT('N', 0), PURR_FORMAT('P', 1), format_of("#,##0.00")};
    for (size_t k = 0; k < 4; k++) {
        for (size_t m = 0; m < sizeof formats / sizeof formats[0]; m++) {
            double d;
            memcpy(&d, &nans[k], sizeof d);
            PURR_CHECK(is(purr_str_add_double(PURR_STR_EMPTY, d, formats[m]), "NaN"));
            float v;
            memcpy(&v, &float_nans[k], sizeof v);
            PURR_CHECK(is(f(v, formats[m]), "NaN"));
            purr_scratch_reset(mark);
        }
    }
    // The longest a format writes: a pattern's 63 digits on each side of the point, of the largest double
    PURR_CHECK(purr_str_add_double(PURR_STR_EMPTY, -DBL_MAX, PURR_PATTERN(63, 1, 63, 63, 0)).bytes == 1 + 309 + 102 + 1 + 63);
    PURR_CHECK(purr_str_add_double(PURR_STR_EMPTY, -DBL_MAX, PURR_FORMAT('P', 17)).bytes == 1 + 311 + 103 + 1 + 17 + 2);
    purr_scratch_reset(mark);
}

PURR_TEST(text_joining)
{
    const uint64_t mark = purr_scratch_mark();
    purr_str x = purr_str_add(PURR_STR_EMPTY, purr_str_from_cstr("ab"));
    const purr_str y = x; // Grows in place below: y keeps its own length
    x = purr_str_add_cstr(x, "c");
    x = purr_str_add_int(x, 7, 0);
    PURR_CHECK(is(x, "abc7") && x.chars == 4);
    PURR_CHECK(is(y, "ab"));
    PURR_CHECK(strcmp(purr_str_c(y), "ab") == 0); // A copy: the byte after it isn't a NUL anymore
    PURR_CHECK(strcmp(purr_str_c(x), "abc7") == 0);
    PURR_CHECK(is(purr_str_add_bool(PURR_STR_EMPTY, false), "false"));
    PURR_CHECK(is(purr_str_add_f2(PURR_STR_EMPTY, purr_f2(1.0f, 0.5f), 0), "(1, 0.5)"));
    PURR_CHECK(is(purr_str_add_color(PURR_STR_EMPTY, PURR_COLOR_RED, 0), "RGBA(1, 0, 0, 1)"));
    PURR_CHECK(is(purr_str_add_entity(PURR_STR_EMPTY, (purr_entity){3, 1}, false), "Entity(0000000000000003:0000000000000001)"));
    PURR_CHECK(is(purr_str_add_entity(PURR_STR_EMPTY, (purr_entity){UINT64_MAX, UINT64_MAX}, false), "Entity(ffffffffffffffff:ffffffffffffffff)"));
    PURR_CHECK(is(purr_str_add_player(PURR_STR_EMPTY, purr_player_from_index(0)), "PlayerID(0)"));
    purr_scratch_reset(mark);
}

PURR_TEST(text_characters)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_str word = purr_str_from_cstr("h\xC3\xA9llo");
    PURR_CHECK(word.chars == 5 && word.bytes == 6);
    PURR_CHECK(is(purr_str_substring(word, 1, 2), "\xC3\xA9l"));
    PURR_CHECK(is(purr_str_substring(word, 3, 99), "lo"));
    PURR_CHECK(is(purr_str_substring(word, -5, 1), "h"));
    PURR_CHECK(is(purr_str_substring_from(word, 9), ""));
    PURR_CHECK(purr_str_index_of(word, purr_str_from_cstr("l")) == 2);
    PURR_CHECK(purr_str_index_of(word, purr_str_from_cstr("z")) == -1);
    PURR_CHECK(purr_str_contains(word, purr_str_from_cstr("\xC3\xA9")));
    PURR_CHECK(purr_str_starts_with(word, purr_str_from_cstr("h")));
    PURR_CHECK(purr_str_ends_with(word, purr_str_from_cstr("lo")));
    PURR_CHECK(is(purr_str_to_upper(word), "H\xC3\xA9LLO"));
    PURR_CHECK(is(purr_str_trim(purr_str_from_cstr("  hi \n")), "hi"));
    PURR_CHECK(is(purr_str_trim_start(purr_str_from_cstr("\t h\xC3\xA9 ")), "h\xC3\xA9 ") && is(purr_str_trim_end(purr_str_from_cstr(" h\xC3\xA9 \r\n")), " h\xC3\xA9"));
    PURR_CHECK(purr_str_trim_start(purr_str_from_cstr("\t h\xC3\xA9 ")).chars == 3 && purr_str_trim_end(purr_str_from_cstr(" h\xC3\xA9 \r\n")).chars == 3);
    PURR_CHECK(is(purr_str_trim_start(purr_str_from_cstr(" \n")), "") && is(purr_str_trim_end(purr_str_from_cstr(" \n")), "") && is(purr_str_trim_end(PURR_STR_EMPTY), ""));
    PURR_CHECK(is(purr_str_pad_left(word, 8, '.'), "...h\xC3\xA9llo") && is(purr_str_pad_right(word, 7, 0x20AC), "h\xC3\xA9llo\xE2\x82\xAC\xE2\x82\xAC"));
    PURR_CHECK(purr_str_pad_right(word, 7, 0x20AC).chars == 7 && purr_str_pad_right(word, 7, 0x20AC).bytes == 12);
    PURR_CHECK(is(purr_str_pad_left(word, 5, '.'), "h\xC3\xA9llo") && is(purr_str_pad_left(word, INT32_MIN, '.'), "h\xC3\xA9llo") && is(purr_str_pad_left(word, 9, 0), "h\xC3\xA9llo") && is(purr_str_pad_left(word, 9, -7), "h\xC3\xA9llo"));
    PURR_CHECK(is(purr_str_pad_right(PURR_STR_EMPTY, 3, '0'), "000"));
    PURR_CHECK(is(purr_str_repeat(purr_str_from_cstr("a\xC3\xA9"), 3), "a\xC3\xA9" "a\xC3\xA9" "a\xC3\xA9") && purr_str_repeat(purr_str_from_cstr("a\xC3\xA9"), 3).chars == 6);
    PURR_CHECK(is(purr_str_repeat(word, 0), "") && is(purr_str_repeat(word, -4), "") && is(purr_str_repeat(PURR_STR_EMPTY, INT32_MAX), "") && purr_str_repeat(word, 1000).chars == 5000);
    PURR_CHECK(is(purr_str_insert(word, 2, purr_str_from_cstr("--")), "h\xC3\xA9--llo") && purr_str_insert(word, 2, purr_str_from_cstr("--")).chars == 7);
    PURR_CHECK(is(purr_str_insert(word, -1, purr_str_from_cstr("x")), "xh\xC3\xA9llo") && is(purr_str_insert(word, 99, purr_str_from_cstr("x")), "h\xC3\xA9llox") && is(purr_str_insert(PURR_STR_EMPTY, 0, word), "h\xC3\xA9llo"));
    PURR_CHECK(purr_str_last_index_of(word, purr_str_from_cstr("l")) == 3 && purr_str_last_index_of(word, purr_str_from_cstr("h\xC3\xA9")) == 0 && purr_str_last_index_of(word, purr_str_from_cstr("hello world")) == -1);
    PURR_CHECK(purr_str_last_index_of(word, PURR_STR_EMPTY) == 5 && purr_str_last_index_of_char(word, 0xE9) == 1 && purr_str_last_index_of_char(word, 0) == -1 && purr_str_last_index_of_char(word, -7) == -1);
    PURR_CHECK(purr_str_index_of_from(word, purr_str_from_cstr("l"), 3) == 3 && purr_str_index_of_from(word, purr_str_from_cstr("h"), 1) == -1 && purr_str_index_of_from(word, purr_str_from_cstr("l"), -7) == 2);
    PURR_CHECK(is(purr_str_replace(purr_str_from_cstr("a-b-c"), purr_str_from_cstr("-"), purr_str_from_cstr("+=")), "a+=b+=c"));
    PURR_CHECK(purr_str_eq(purr_str_from_cstr("cat"), purr_str_add_cstr(PURR_STR_EMPTY, "cat")));
    purr_scratch_reset(mark);
}

PURR_TEST(text_chars_by_index_and_in_turn)
{
    const purr_str plain = purr_str_from_cstr("abc");
    PURR_CHECK(purr_str_char(plain, 0) == 'a' && purr_str_char(plain, 2) == 'c');
    PURR_CHECK(purr_str_char(plain, 3) == 0 && purr_str_char(plain, -1) == 0 && purr_str_char(plain, INT32_MAX) == 0
               && purr_str_char(plain, INT32_MIN) == 0 && purr_str_char(PURR_STR_EMPTY, 0) == 0);

    const purr_str wide = purr_str_from_cstr("a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80z");
    static const int32_t codes[] = {'a', 0xE9, 0x20AC, 0x1F600, 'z'};
    PURR_REQUIRE(wide.chars == 5 && wide.bytes == 11);
    int32_t at = 0;
    for (int32_t k = 0; k < 5; k++) {
        PURR_CHECK(purr_str_char(wide, k) == codes[k]);
        PURR_CHECK(purr_str_next(wide, &at) == codes[k]);
    }
    PURR_CHECK(at == wide.bytes && purr_str_next(wide, &at) == 0 && at == wide.bytes);
    PURR_CHECK(purr_str_char(wide, 5) == 0 && purr_str_char(wide, -1) == 0);

    char bytes[3 * 200 + 1];
    int32_t expected[200];
    int32_t n = 0;
    for (int32_t k = 0; k < 200; k++) {
        if (k % 5 == 2) {
            bytes[n++] = (char)0xC3;
            bytes[n++] = (char)(0x80 + k % 0x40);
            expected[k] = 0xC0 + k % 0x40;
        } else if (k % 7 == 3) {
            bytes[n++] = (char)0xE2;
            bytes[n++] = (char)0x82;
            bytes[n++] = (char)(0x80 + k % 0x40);
            expected[k] = 0x2080 + k % 0x40;
        } else {
            bytes[n++] = (char)('a' + k % 26);
            expected[k] = 'a' + k % 26;
        }
    }
    bytes[n] = '\0';
    const purr_str mixed = {bytes, n, 200};
    at = 0;
    for (int32_t k = 0; k < 200; k++) {
        PURR_CHECK(purr_str_char(mixed, k) == expected[k]);
        PURR_CHECK(purr_str_next(mixed, &at) == expected[k]);
    }
    PURR_CHECK(purr_str_char(mixed, 200) == 0);

    const purr_str piece = purr_str_substring(wide, 1, 2);
    PURR_CHECK(piece.ptr == wide.ptr + 1 && piece.bytes == 5 && piece.chars == 2);
    PURR_CHECK(purr_str_char(piece, 0) == 0xE9 && purr_str_char(piece, 1) == 0x20AC && purr_str_char(piece, 2) == 0);
    const purr_str letters = purr_str_substring(plain, 0, 2);
    PURR_CHECK(letters.ptr == plain.ptr && purr_str_char(letters, 1) == 'b' && purr_str_char(letters, 2) == 0);
    at = 2;
    PURR_CHECK(purr_str_next(letters, &at) == 0);
}

PURR_TEST(text_compare_orders_by_bytes_then_length)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_str empty = PURR_STR_EMPTY;
    const purr_str none = {NULL, 0, 0};
    PURR_CHECK(purr_str_compare(empty, empty) == 0);
    PURR_CHECK(purr_str_compare(none, empty) == 0 && purr_str_compare(empty, none) == 0);
    PURR_CHECK(purr_str_compare(empty, purr_str_from_cstr("a")) == -1);
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("a"), none) == 1);
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("apple"), purr_str_from_cstr("apple")) == 0);
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("apple"), purr_str_add_cstr(PURR_STR_EMPTY, "apple")) == 0);
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("apple"), purr_str_from_cstr("apples")) == -1);
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("apples"), purr_str_from_cstr("apple")) == 1);
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("apple"), purr_str_from_cstr("banana")) == -1);
    // Ordinal: every capital before every small letter, a digit before both
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("Zebra"), purr_str_from_cstr("apple")) == -1);
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("9"), purr_str_from_cstr("A")) == -1);
    // A byte past 0x7F is no negative number: "é" (C3 A9) after "z"
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("\xC3\xA9"), purr_str_from_cstr("z")) == 1);
    // Code point order, where .NET's ordinal (by UTF-16 unit) differs: U+E000 (EE 80 80) and U+FFFD (EF BF BD)
    // before U+1F600 (F0 9F 98 80), whose UTF-16 (D83D DE00) .NET puts before both
    const purr_str private_use = purr_str_from_cstr("\xEE\x80\x80");
    const purr_str replacement = purr_str_from_cstr("\xEF\xBF\xBD");
    const purr_str smile = purr_str_from_cstr("\xF0\x9F\x98\x80");
    PURR_CHECK(purr_str_compare(private_use, smile) == -1 && purr_str_compare(smile, private_use) == 1);
    PURR_CHECK(purr_str_compare(replacement, smile) == -1);
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("\xED\x9F\xBF"), private_use) == -1); // U+D7FF before U+E000 in both
    // Bytes that are no UTF-8 compare as bytes, past the text's own end nothing is read
    const char stray[] = {'a', (char)0xFF, 'b', (char)0x80};
    const purr_str cut = {stray, 2, 2};
    const purr_str longer = {stray, 4, 4};
    PURR_CHECK(purr_str_compare(cut, longer) == -1 && purr_str_compare(longer, cut) == 1);
    PURR_CHECK(purr_str_compare(cut, purr_str_from_cstr("a\x7F")) == 1);
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("a"), purr_str_from_cstr("a\0b")) == 0); // C text ends at its NUL
    const purr_str with_nul = {"a\0b", 3, 3};
    PURR_CHECK(purr_str_compare(purr_str_from_cstr("a"), with_nul) == -1 && purr_str_compare(with_nul, purr_str_from_cstr("a\x01")) == -1);
    purr_scratch_reset(mark);
}

// Each folding comparison gives what the capital (small) copies compared give, whatever the bytes, and makes no copy
PURR_TEST(text_compare_folded_is_that_of_the_copies)
{
    const uint64_t mark = purr_scratch_mark();
    static const char *const texts[] = {"", "a", "A", "apple", "APPLE", "Apples", "banana", "_", "[", "@", "`", "{", "z", "Z", "a_b", "AzB",
                                        "item_weapon_sword_01", "Item_Weapon_Sword_01", "ITEM_WEAPON_SWORD_02", "item_weapon_sword_0",
                                        "12345678a", "12345678A", "1234567a9", "\xC3\xA9", "\xC3\x89", "\xE1", "\xC1", "\xFF", "\x7F"};
    enum { count = sizeof texts / sizeof texts[0] };
    for (int upper = 0; upper < 2; upper++) {
        for (int i = 0; i < count; i++) {
            for (int k = 0; k < count; k++) {
                const purr_str a = purr_str_from_cstr(texts[i]), b = purr_str_from_cstr(texts[k]);
                const purr_str x = upper ? purr_str_to_upper(a) : purr_str_to_lower(a), y = upper ? purr_str_to_upper(b) : purr_str_to_lower(b);
                const int32_t order = purr_str_compare(x, y);
                const bool same = purr_str_eq(x, y), to = purr_str_eq(x, b);
                const uint64_t top = purr_scratch_mark();
                PURR_CHECK(purr_str_compare_folded(a, b, upper) == order);
                PURR_CHECK(purr_str_eq_folded(a, b) == same);
                PURR_CHECK(purr_str_folds_to(a, b, upper) == to);
                PURR_CHECK(purr_scratch_mark() == top);
                purr_scratch_reset(mark);
            }
        }
    }
    const purr_str none = {NULL, 0, 0};
    PURR_CHECK(purr_str_compare_folded(none, PURR_STR_EMPTY, true) == 0 && purr_str_eq_folded(none, PURR_STR_EMPTY) && purr_str_folds_to(none, none, false));
    PURR_CHECK(purr_str_compare_folded(none, purr_str_from_cstr("a"), true) == -1);
}

PURR_TEST(text_chars_of_bytes_that_are_none)
{
    static const struct {
        const char *bytes;
        int32_t count;
    } wrong[] = {
        {"\xFF", 1},             // Starts nothing
        {"\xC3", 1},             // Cut short
        {"\xE2\x82", 2},         // Cut short
        {"\xC0\x80", 2},         // Zero, the long way
        {"\xE0\x80\xA9", 3},     // An overlong three
        {"\xED\xA0\x80", 3},     // U+D800
        {"\xF4\x90\x80\x80", 4}, // Past U+10FFFF
        {"a\x80", 2},            // A byte that continues nothing after one that needs none
    };
    for (size_t k = 0; k < sizeof wrong / sizeof wrong[0]; k++) {
        const purr_str text = {wrong[k].bytes, wrong[k].count, purr_utf8_chars(wrong[k].bytes, wrong[k].count)};
        PURR_REQUIRE(text.chars == 1);
        int32_t at = 0;
        PURR_CHECK(purr_str_char(text, 0) == 0xFFFD);
        PURR_CHECK(purr_str_next(text, &at) == 0xFFFD && at == text.bytes);
        PURR_CHECK(purr_str_char(text, 1) == 0);
    }
    const purr_str stray = {"\x80\x80z", 3, 1};
    int32_t at = 0;
    PURR_CHECK(purr_str_char(stray, 0) == 'z' && purr_str_next(stray, &at) == 'z' && at == 3);
    const purr_str lying = {"ab", 2, 9};
    at = 0;
    PURR_CHECK(purr_str_char(lying, 5) == 0 && purr_str_next(lying, &at) == 'a' && purr_str_next(lying, &at) == 'b'
               && purr_str_next(lying, &at) == 0 && at == 2);
}

PURR_TEST(text_chars_joined_and_searched)
{
    const uint64_t mark = purr_scratch_mark();
    PURR_CHECK(purr_char_of('a') == 'a' && purr_char_of(0x10FFFF) == 0x10FFFF && purr_char_of(0xD7FF) == 0xD7FF && purr_char_of(0xE000) == 0xE000);
    PURR_CHECK(purr_char_of(-1) == 0 && purr_char_of(0x110000) == 0 && purr_char_of(0xD800) == 0 && purr_char_of(0xDFFF) == 0
               && purr_char_of(INT32_MIN) == 0 && purr_char_of(INT32_MAX) == 0);

    purr_str s = purr_str_add_char(PURR_STR_EMPTY, 'h');
    s = purr_str_add_char(s, 0xE9);
    s = purr_str_add_char(s, 0);
    s = purr_str_add_char(s, -5);
    s = purr_str_add_char(s, 0xD800);
    s = purr_str_add_char(s, 0x1F600);
    PURR_CHECK(is(s, "h\xC3\xA9\xF0\x9F\x98\x80") && s.chars == 3);
    PURR_CHECK(is(purr_str_add_char_quoted(PURR_STR_EMPTY, 'a'), "'a'"));
    PURR_CHECK(is(purr_str_add_char_quoted(PURR_STR_EMPTY, 0), "'\\0'"));
    PURR_CHECK(is(purr_str_add_char_quoted(PURR_STR_EMPTY, 0x20AC), "'\xE2\x82\xAC'"));

    const purr_str word = purr_str_from_cstr("h\xC3\xA9llo");
    PURR_CHECK(purr_str_index_of_char(word, 'l') == 2 && purr_str_index_of_char(word, 0xE9) == 1 && purr_str_index_of_char(word, 'z') == -1);
    PURR_CHECK(purr_str_index_of_char(word, 0) == -1 && purr_str_index_of_char(word, -1) == -1 && purr_str_index_of_char(word, 0x110000) == -1);
    PURR_CHECK(purr_str_contains_char(word, 'o') && !purr_str_contains_char(word, 'x') && !purr_str_contains_char(word, 0)
               && !purr_str_contains_char(PURR_STR_EMPTY, 'a'));
    PURR_CHECK(purr_str_starts_with_char(word, 'h') && !purr_str_starts_with_char(word, 0xE9) && !purr_str_starts_with_char(PURR_STR_EMPTY, 'h'));
    PURR_CHECK(purr_str_ends_with_char(word, 'o') && !purr_str_ends_with_char(word, 'l') && !purr_str_ends_with_char(word, 0));
    PURR_CHECK(is(purr_str_replace_char(word, 'l', 'L'), "h\xC3\xA9LLo"));
    PURR_CHECK(is(purr_str_replace_char(word, 0xE9, 'e'), "hello"));
    PURR_CHECK(is(purr_str_replace_char(word, 'l', 0), "h\xC3\xA9o"));
    PURR_CHECK(is(purr_str_replace_char(word, 'z', 'y'), "h\xC3\xA9llo") && is(purr_str_replace_char(word, -1, 'y'), "h\xC3\xA9llo"));
    purr_scratch_reset(mark);
}

static int32_t plain_find(const purr_str text, const purr_str needle)
{
    for (int32_t at = 0; at <= text.bytes - needle.bytes; at++) {
        if (memcmp(text.ptr + at, needle.ptr, (size_t)needle.bytes) == 0) return at;
    }
    return -1;
}

static void check_search(const purr_str text, const purr_str needle)
{
    const int32_t expected = plain_find(text, needle);
    PURR_CHECK(purr_str_contains(text, needle) == (expected >= 0));
    PURR_CHECK(purr_str_index_of(text, needle) == (expected < 0 ? -1 : purr_utf8_chars(text.ptr, expected)));
}

PURR_TEST(text_search_periods_and_counted_bytes)
{
    char text[64], needle[40];
    for (uint32_t pattern = 0; pattern < 32; pattern++) {
        for (int32_t j = 0; j < 40; j++) needle[j] = (pattern & (1u << (j / 8))) ? 'b' : 'a';
        for (uint32_t bits = 0; bits < 256; bits++) {
            for (int32_t j = 0; j < 64; j++) text[j] = (bits & (1u << (j / 8))) ? 'b' : 'a';
            check_search((purr_str){text, 64, 64}, (purr_str){needle, 40, 40});
        }
    }
    char varied[513], part[129];
    uint32_t seed = 17;
    for (int32_t round = 0; round < 2000; round++) {
        const int32_t length = 1 + round % 513;
        const int32_t count = round % 130;
        for (int32_t j = 0; j < length; j++) {
            seed = seed * 1664525u + 1013904223u;
            varied[j] = (char)(seed >> (round % 2 ? 30 : 24));
        }
        for (int32_t j = 0; j < count; j++) {
            seed = seed * 1664525u + 1013904223u;
            part[j] = (char)(seed >> (round % 2 ? 30 : 24));
        }
        // The buffers need no NUL and can contain zero or high bytes. Some
        // cases have a planted match; the reference still checks the first one.
        if (count && count <= length && round % 3) {
            memcpy(varied + (round % (length - count + 1)), part, (size_t)count);
        }
        check_search((purr_str){varied, length, purr_utf8_chars(varied, length)},
                     (purr_str){part, count, purr_utf8_chars(part, count)});
    }
    check_search(PURR_STR_EMPTY, PURR_STR_EMPTY);
    check_search(PURR_STR_EMPTY, purr_str_from_cstr("missing"));
}

PURR_TEST(text_search_long_repeated_prefix)
{
    const uint64_t mark = purr_scratch_mark();
    const int32_t bytes = 1024 * 1024, count = 16 * 1024;
    char *text = malloc((size_t)bytes);
    char *needle = malloc((size_t)count);
    PURR_REQUIRE(text && needle);
    memset(text, 'a', (size_t)bytes);
    memset(needle, 'a', (size_t)count);
    needle[count - 1] = 'b';
    const purr_str value = {text, bytes, bytes}, pattern = {needle, count, count};
    PURR_CHECK(!purr_str_contains(value, pattern));
    PURR_CHECK(purr_str_index_of(value, pattern) == -1);
    PURR_CHECK(purr_str_replace(value, pattern, purr_str_from_cstr("x")).ptr == value.ptr);
    text[bytes - 1] = 'b';
    PURR_CHECK(purr_str_index_of(value, pattern) == bytes - count);
    const purr_str replaced = purr_str_replace(value, pattern, purr_str_from_cstr("x"));
    PURR_CHECK(replaced.bytes == bytes - count + 1 && replaced.chars == replaced.bytes);
    PURR_CHECK(replaced.ptr[replaced.bytes - 1] == 'x');
    PURR_CHECK(memcmp(replaced.ptr, text, (size_t)(bytes - count)) == 0);
    free(needle);
    free(text);
    purr_scratch_reset(mark);
}

PURR_TEST(text_replace_keeps_nonoverlapping_matches)
{
    const uint64_t mark = purr_scratch_mark();
    PURR_CHECK(is(purr_str_replace(purr_str_from_cstr("aaaaa"), purr_str_from_cstr("aa"), purr_str_from_cstr("b")), "bba"));
    PURR_CHECK(is(purr_str_replace(purr_str_from_cstr("aaaa"), purr_str_from_cstr("aa"), PURR_STR_EMPTY), ""));
    PURR_CHECK(is(purr_str_replace(purr_str_from_cstr("unchanged"), PURR_STR_EMPTY, purr_str_from_cstr("x")), "unchanged"));
    const purr_str unicode = purr_str_from_cstr("h\xC3\xA9-h\xC3\xA9");
    const purr_str replaced = purr_str_replace(unicode, purr_str_from_cstr("h\xC3\xA9"), purr_str_from_cstr("\xE2\x98\x83"));
    PURR_CHECK(is(replaced, "\xE2\x98\x83-\xE2\x98\x83") && replaced.chars == 3);
    purr_scratch_reset(mark);
}

// What was typed, as text: each code point as UTF-8, with what isn't a
// character left out, and no more of them than a poll holds.
PURR_TEST(text_typed_is_utf8_without_what_is_no_character)
{
    const uint64_t mark = purr_scratch_mark();
    purr_typed typed = {.count = 3, .chars = {'h', 0xE9, 0xD800}};
    const purr_str said = purr_str_typed(&typed);
    PURR_CHECK(said.bytes == 3 && said.chars == 2 && memcmp(said.ptr, "h\xC3\xA9", 3) == 0);
    typed.count = 0;
    PURR_CHECK(purr_str_typed(&typed).bytes == 0);
    // A count past what a poll holds reads only what's there
    for (uint32_t i = 0; i < PURR_TEXT_MAX; i++) typed.chars[i] = 'a';
    typed.count = PURR_TEXT_MAX + 7u;
    const purr_str full = purr_str_typed(&typed);
    PURR_CHECK(full.bytes == (int32_t)PURR_TEXT_MAX && full.chars == (int32_t)PURR_TEXT_MAX);
    purr_scratch_reset(mark);
}
