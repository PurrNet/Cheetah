#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/nan.h"
#include "purr/net.h"
#include "purr_test.h"

// purr_hash_wide written the plain way, a word at a time, to compare with the engine's vector version. Its keys, start values and end are net.c's, repeated here.
static const uint64_t key[24] = {
    0xF1D471BF300D2ACAull, 0xB98D6EEDD4DBCB43ull, 0xE41EE98106E4C3FCull, 0x9C8A5940DDCAF100ull,
    0x11B96D3559621C0Full, 0x2F6492F64C4825C7ull, 0x4F68DFF234BD3F70ull, 0x5117AE9AB1A42248ull,
    0xAD0C1209D1D3DB34ull, 0xAC457600ABAB1F16ull, 0x4B606D258A0FA763ull, 0x043784BAA9E95F59ull,
    0x0AE390D1EF5642B1ull, 0x9D695D2FAB53C13Bull, 0x532E68DCA3E90347ull, 0xF8E6E506A1500E40ull,
    0x47CDFC62D58F7BF2ull, 0x296BDD3EE2449306ull, 0x1F8513F3B10D4892ull, 0xDB64DF13CE0E619Full,
    0xABEF04B0B493CF32ull, 0x5ECC859D5BDACECEull, 0x8D192B91AAD61BCDull, 0xC15E687D2404F4AAull,
};

static const uint64_t start[8] = {
    0xAD7D5C3025A25336ull, 0x2F00DA7797F2515Aull, 0x1934E91F08D7208Cull, 0xF312F6ED745EF31Aull,
    0x0662C9D801DEFBCEull, 0xA776B25C6399975Aull, 0x7821036870D8D6C0ull, 0x0373291AABC48B14ull,
};

static uint64_t step(uint64_t h, const uint64_t word)
{
    h ^= word * 0xBF58476D1CE4E5B9ull;
    return (h << 27 | h >> 37) * 0x94D049BB133111EBull;
}

static uint32_t half_at(const uint8_t *p, const size_t at, const size_t size)
{
    uint32_t half = 0;
    for (size_t k = 0; k < 4u && at + k < size; k++) half |= (uint32_t)p[at + k] << (8u * k);
    return half == 0x7FC00000u || half == 0x7FF80000u ? half | 0x80000000u : half; // Every NaN the one (purr/nan.h)
}

static uint64_t word_at(const uint8_t *p, const size_t at, const size_t size)
{
    return half_at(p, at, size) | (uint64_t)half_at(p, at + 4u, size) << 32;
}

static uint64_t plain(const uint8_t *p, const size_t size)
{
    uint64_t acc[8];
    memcpy(acc, start, sizeof acc);
    const size_t stripes = (size + 63u) / 64u;
    for (size_t n = 0; n < stripes; n++) {
        for (uint32_t j = 0; j < 8u; j++) {
            const uint64_t d = word_at(p, 64u * n + 8u * j, size);
            const uint64_t dk = d ^ key[n % 16u + j];
            acc[j ^ 1u] += d;
            acc[j] += (dk & 0xFFFFFFFFu) * (dk >> 32);
        }
        if (n % 16u == 15u) {
            for (uint32_t j = 0; j < 8u; j++) acc[j] = ((acc[j] ^ acc[j] >> 47) ^ key[16u + j]) * 0x9E3779B1u;
        }
    }
    uint64_t h = step(0x9E3779B97F4A7C15ull, (uint64_t)size);
    for (uint32_t j = 0; j < 8u; j++) h = step(h, acc[j]);
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33;
    return h;
}

static int compare_hashes(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void fill(uint8_t *p, const size_t size, uint32_t dice)
{
    for (size_t i = 0; i < size; i++) {
        dice = dice * 1664525u + 1013904223u;
        p[i] = (uint8_t)(dice >> 24);
    }
}

PURR_TEST(hash_wide_is_stripes_of_products)
{
    enum { ROOM = 16384 + 64 };
    uint8_t *p = malloc(ROOM), *z = calloc(1, ROOM);
    PURR_REQUIRE(p && z);
    fill(p, ROOM, 7u);
    for (size_t size = 0; size <= 300u; size++) {
        for (size_t at = 0; at < 8u; at += 3u) {
            const uint64_t want = plain(p + at, size);
            PURR_REQUIRE(purr_hash_wide(p + at, size) == want);
            PURR_REQUIRE(purr_hash_wide_baseline(p + at, size) == want);
        }
        PURR_REQUIRE(purr_hash_wide(z, size) == plain(z, size));
    }
    static const size_t sizes[] = {960, 1023, 1024, 1025, 1087, 1088, 2047, 2048, 2049, 4095, 4096, 4097, 8192, 15360, 16000, 16383, 16384};
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        for (size_t at = 0; at < 64u; at += 21u) {
            const uint64_t want = plain(p + at, sizes[s]);
            PURR_CHECK(purr_hash_wide(p + at, sizes[s]) == want);
            PURR_CHECK(purr_hash_wide_baseline(p + at, sizes[s]) == want);
        }
        PURR_CHECK(purr_hash_wide(z, sizes[s]) == plain(z, sizes[s]));
        PURR_CHECK(purr_hash_wide_baseline(z, sizes[s]) == plain(z, sizes[s]));
    }
    free(p);
    free(z);
}

PURR_TEST(hash_wide_tells_pages_apart)
{
    enum { PAGE = 16384 };
    uint8_t *p = malloc(PAGE);
    PURR_REQUIRE(p);
    fill(p, PAGE, 99u);
    const uint64_t whole = purr_hash_wide(p, PAGE);
    int same = 0;
    for (size_t i = 0; i < PAGE; i++) {
        const uint8_t bit = (uint8_t)(1u << (i % 8u));
        p[i] ^= bit;
        same += purr_hash_wide(p, PAGE) == whole;
        p[i] ^= bit;
    }
    PURR_CHECK(same == 0);
    PURR_CHECK(purr_hash_wide(p, PAGE) == whole);

    // 2 KiB of zeros: two blocks, so pairs of stripes in one block and across a scramble
    enum { RUN = 2048, STRIPES = RUN / 64 };
    memset(p, 0, RUN);
    static const uint32_t places[] = {0, 31, 32, 33, 62, 63};
    enum { PLACES = sizeof places / sizeof places[0], RUNS = 1 + 8 * PLACES * STRIPES * (STRIPES - 1) / 2 };
    uint64_t *h = malloc(sizeof *h * RUNS);
    PURR_REQUIRE(h);
    size_t count = 0;
    h[count++] = purr_hash_wide(p, RUN);
    for (uint32_t word = 0; word < 8u; word++) {
        for (uint32_t place = 0; place < PLACES; place++) {
            const size_t bit = 64u * word + places[place];
            for (size_t s = 0; s < STRIPES; s++) {
                for (size_t t = s + 1u; t < STRIPES; t++) {
                    const size_t x = 512u * s + bit, y = 512u * t + bit;
                    p[x / 8u] ^= (uint8_t)(1u << (x % 8u));
                    p[y / 8u] ^= (uint8_t)(1u << (y % 8u));
                    h[count++] = purr_hash_wide(p, RUN);
                    p[x / 8u] ^= (uint8_t)(1u << (x % 8u));
                    p[y / 8u] ^= (uint8_t)(1u << (y % 8u));
                }
            }
        }
    }
    PURR_REQUIRE(count == RUNS);
    qsort(h, count, sizeof *h, compare_hashes);
    for (size_t i = 1; i < count; i++) same += h[i] == h[i - 1u];
    PURR_CHECK(same == 0);
    free(h);

    enum { LONGEST = 2100 };
    memset(p, 0, LONGEST);
    uint64_t lengths[LONGEST + 1];
    for (size_t size = 0; size <= LONGEST; size++) lengths[size] = purr_hash_wide(p, size);
    qsort(lengths, LONGEST + 1, sizeof *lengths, compare_hashes);
    for (size_t i = 1; i <= LONGEST; i++) same += lengths[i] == lengths[i - 1u];
    PURR_CHECK(same == 0);
    free(p);
}

PURR_TEST(hash_wide_is_the_same_everywhere)
{
    enum { PAGE = 16384 };
    uint8_t *p = malloc(PAGE);
    PURR_REQUIRE(p);
    for (size_t i = 0; i < PAGE; i++) p[i] = (uint8_t)(i * 31u + (i >> 8));
    const uint64_t got[4] = {purr_hash_wide(p, 0), purr_hash_wide(p + 1, 1), purr_hash_wide(p, 45), purr_hash_wide(p, PAGE)};
    static const uint64_t expected[4] = {0x07FC10953F5EA411ull, 0xCE911F489DBA695Eull, 0x27F0D06EC69445ACull, 0x0E65FC98EFF6165Eull};
    for (int i = 0; i < 4; i++) {
        if (got[i] != expected[i]) printf("    hash %d is 0x%016llXull\n", i, (unsigned long long)got[i]);
        PURR_CHECK(got[i] == expected[i]);
    }
    free(p);
}

// Each CPU's NaN, of a float and of a double, hashes as the other's, wherever in a run it is and however long the run,
// and nothing that only looks like one does.
PURR_TEST(hash_takes_every_nan_for_one)
{
    enum { ROOM = 4096 };
    static uint8_t a[ROOM + 8], b[ROOM + 8];
    static const uint32_t ones[2][2] = {{0x7FC00000u, 0xFFC00000u}, {0x7FF80000u, 0xFFF80000u}};
    static const size_t sizes[] = {4, 8, 12, 20, 60, 64, 68, 100, 1020, 1024, 1028, 1084, 2048, 2060, 4096};
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        const size_t size = sizes[s];
        for (size_t at = 0; at + 4u <= size; at += size > 1100u ? 52u : 4u) {
            for (int kind = 0; kind < 2; kind++) {
                fill(a, size, (uint32_t)(at + size));
                memcpy(b, a, size);
                memcpy(a + at, &ones[kind][0], 4);
                memcpy(b + at, &ones[kind][1], 4);
                PURR_REQUIRE(purr_hash_wide(a, size) == purr_hash_wide(b, size));
                PURR_REQUIRE(purr_hash_wide_baseline(a, size) == purr_hash_wide_baseline(b, size));
                PURR_REQUIRE(purr_hash_wide(a, size) == plain(a, size) && purr_hash_wide(b, size) == plain(b, size));
                PURR_REQUIRE(purr_hash_wide_baseline(a, size) == plain(a, size));
                PURR_REQUIRE(purr_hash(a, size) == purr_hash(b, size));
                PURR_REQUIRE(purr_nan_any(a, size));
                purr_sha256 x, y;
                uint8_t dx[32], dy[32];
                purr_sha256_init(&x);
                purr_sha256_init(&y);
                purr_nan_sha256(&x, a, size);
                purr_nan_sha256(&y, b, size);
                purr_sha256_end(&x, dx);
                purr_sha256_end(&y, dy);
                PURR_REQUIRE(memcmp(dx, dy, sizeof dx) == 0);
                purr_nan_words(a, a, size);
                PURR_REQUIRE(memcmp(a, b, size) == 0 || purr_nan_any(b, size));
            }
        }
    }
    // Ints at and past a NaN's bits, infinity and the NaNs with a number in them keep hashes of their own
    static const uint32_t others[] = {0x7F800000u, 0xFF800000u, 0x7FBFFFFFu, 0x7FC00001u, 0xFFC00001u, 0x7FFFFFFFu,
                                      0xFFFFFFFFu, 0x7FF80001u, 0x3FC00000u, 0x7FC00000u, 0x7FF80000u};
    enum { OTHERS = sizeof others / sizeof others[0] };
    uint64_t wide[OTHERS], small[OTHERS];
    for (int i = 0; i < OTHERS; i++) {
        memset(a, 0, 2048);
        memcpy(a + 1032, &others[i], 4);
        wide[i] = purr_hash_wide(a, 2048);
        small[i] = purr_hash(a, 2048);
        PURR_CHECK(wide[i] == plain(a, 2048) && wide[i] == purr_hash_wide_baseline(a, 2048));
        for (int k = 0; k < i; k++) PURR_CHECK(wide[i] != wide[k] && small[i] != small[k]);
    }
}

// A value's floats made the one, its ints left alone, and two values the same but for that.
PURR_TEST(hash_nans_of_a_value_are_its_floats)
{
    typedef struct value { float f; int32_t i; double d; int32_t last; int32_t pad; } value;
    static const purr_floats floats[] = {{0, 1, false}, {8, 1, true}};
    const uint32_t f = 0x7FC00000u;
    const uint64_t d = UINT64_C(0x7FF8000000000000);
    value a = {0}, b;
    memcpy(&a.f, &f, 4);
    memcpy(&a.i, &f, 4);
    memcpy(&a.d, &d, 8);
    memcpy(&a.last, &f, 4);
    b = a;
    purr_nan_one(&b, floats, 2);
    uint32_t bf;
    uint64_t bd;
    memcpy(&bf, &b.f, 4);
    memcpy(&bd, &b.d, 8);
    PURR_CHECK(bf == 0xFFC00000u && bd == UINT64_C(0xFFF8000000000000) && b.i == a.i && b.last == a.last);
    PURR_CHECK(purr_nan_same(&a, &b, sizeof a, floats, 2));
    b.i ^= (int32_t)0x80000000u;
    PURR_CHECK(!purr_nan_same(&a, &b, sizeof a, floats, 2));
    b.i = a.i;
    b.last++;
    PURR_CHECK(!purr_nan_same(&a, &b, sizeof a, floats, 2));
    value many[40];
    for (int i = 0; i < 40; i++) many[i] = a;
    purr_nan_each(many, sizeof many, sizeof a, floats, 2);
    b.last = a.last;
    for (int i = 0; i < 40; i++) PURR_CHECK(memcmp(&many[i], &b, sizeof b) == 0);
}

PURR_TEST(hash_inline_words_match_hash_more_and_end)
{
    static const uint64_t vals[] = {
        0ull, 1ull, 0xFFFFFFFFFFFFFFFFull, 0x0123456789ABCDEFull,
        0x000000007FC00000ull, 0x7FC0000000000000ull, 0x7FC000007FC00000ull,
        0x7FF8000000000000ull, 0x000000007FF80000ull, 0xFFC000007FF80000ull,
        0x7FC000017FF80001ull, 0x7FBF00007FF7FFFFull,
    };
    const size_t n = sizeof vals / sizeof vals[0];
    for (size_t i = 0; i < n; i++) {
        const uint64_t seed = PURR_HASH_START ^ (i * 0x9E3779B97F4A7C15ull);
        const uint64_t v = vals[i];
        const uint64_t got1 = purr_hash_finish(purr_hash_u64(seed, v));
        const uint64_t want1 = purr_hash_end(purr_hash_more(seed, &v, sizeof v));
        PURR_CHECK(got1 == want1);
        for (size_t j = 0; j < n; j++) {
            const uint64_t pair[2] = {vals[i], vals[j]};
            const uint64_t got2 = purr_hash_finish(purr_hash_u64x2(seed, pair[0], pair[1]));
            const uint64_t want2 = purr_hash_end(purr_hash_more(seed, pair, sizeof pair));
            PURR_CHECK(got2 == want2);
        }
    }
}

PURR_TEST(hash_lanes_match_inline_seeded)
{
    enum { MAX_LANES = 17, ROWS = 5 };
    static const uint32_t special32[] = {
        0u, 1u, 0x3F800000u, 0x80000000u, 0x7FC00000u, 0xFFC00000u, 0x7FF80000u, 0xFFF80000u, 0x7FC00001u, 0x7FFFFFFFu,
    };
    uint32_t storage4[MAX_LANES][ROWS];
    const uint8_t *lanes4[MAX_LANES];
    for (uint32_t k = 0; k < MAX_LANES; k++) {
        lanes4[k] = (const uint8_t *)storage4[k];
        for (uint32_t r = 0; r < ROWS; r++) {
            storage4[k][r] = special32[(k * 3u + r * 5u) % (sizeof special32 / sizeof special32[0])] ^ (r == 4 ? 0x13579BDFu * k : 0u);
        }
    }
    for (uint32_t count = 1; count <= MAX_LANES; count++) {
        const uint64_t seed = PURR_HASH_START ^ (0x9E3779B97F4A7C15ull * count);
        for (uint32_t r = 0; r < ROWS; r++) {
            uint32_t flat[MAX_LANES];
            for (uint32_t k = 0; k < count; k++) flat[k] = storage4[k][r];
            for (int nan = 0; nan < 2; nan++) {
                const uint64_t got = purr_hash_lanes4(seed, lanes4, r, count, nan != 0);
                const uint64_t want = purr_hash_inline_seeded(seed, flat, (size_t)count * 4u, nan != 0);
                PURR_CHECK(got == want);
            }
        }
    }

    uint64_t storage8[MAX_LANES][ROWS];
    const uint8_t *lanes8[MAX_LANES];
    for (uint32_t k = 0; k < MAX_LANES; k++) {
        lanes8[k] = (const uint8_t *)storage8[k];
        for (uint32_t r = 0; r < ROWS; r++) {
            const uint32_t lo = special32[(k + r) % (sizeof special32 / sizeof special32[0])];
            const uint32_t hi = special32[(k * 2u + r * 3u + 1u) % (sizeof special32 / sizeof special32[0])];
            storage8[k][r] = (uint64_t)lo | ((uint64_t)hi << 32);
        }
    }
    for (uint32_t count = 1; count <= MAX_LANES; count++) {
        const uint64_t seed = PURR_HASH_START ^ (0xBF58476D1CE4E5B9ull * count);
        for (uint32_t r = 0; r < ROWS; r++) {
            uint64_t flat[MAX_LANES];
            for (uint32_t k = 0; k < count; k++) flat[k] = storage8[k][r];
            for (int nan = 0; nan < 2; nan++) {
                const uint64_t got = purr_hash_lanes8(seed, lanes8, r, count, nan != 0);
                const uint64_t want = purr_hash_inline_seeded(seed, flat, (size_t)count * 8u, nan != 0);
                PURR_CHECK(got == want);
            }
        }
    }
}

PURR_TEST(diff_copy_u32_matches_scalar_and_baseline)
{
    uint32_t now_buf[65], was_a[65], was_b[65], init_buf[65];
    uint32_t seed = 0x12345678u;
    for (uint32_t had = 0; had <= 64u; had++) {
        const uint32_t rows_cases[3] = {had, had < 64u ? had + 1u : 64u, 64u};
        for (uint32_t rc = 0; rc < 3u; rc++) {
            const uint32_t rows = rows_cases[rc];
            for (uint32_t mode = 0; mode < 4u; mode++) {
                for (uint32_t i = 0; i < 65u; i++) {
                    seed = seed * 1664525u + 1013904223u;
                    init_buf[i] = seed;
                    now_buf[i] = seed;
                }
                uint64_t expected = 0;
                if (mode == 1u && had > 0u) {
                    const uint32_t idx = seed % had;
                    now_buf[idx] ^= 1u << (seed & 31u);
                    expected |= UINT64_C(1) << idx;
                } else if (mode == 2u) {
                    for (uint32_t i = 0; i < had; i++) {
                        seed = seed * 1664525u + 1013904223u;
                        if (seed & 1u) {
                            now_buf[i] ^= 0x80000001u;
                            expected |= UINT64_C(1) << i;
                        }
                    }
                } else if (mode == 3u) {
                    for (uint32_t i = 0; i < had; i++) {
                        now_buf[i] ^= 0xFFFFFFFFu;
                        expected |= UINT64_C(1) << i;
                    }
                }
                for (uint32_t i = had; i < rows; i++) now_buf[i] ^= 0x5A5A5A5Au;
                memcpy(was_a, init_buf, sizeof was_a);
                memcpy(was_b, init_buf, sizeof was_b);
                const uint64_t got = purr_diff_copy_u32((const uint8_t *)now_buf, (uint8_t *)was_a, had, rows);
                const uint64_t base = purr_diff_copy_u32_baseline((const uint8_t *)now_buf, (uint8_t *)was_b, had, rows);
                PURR_REQUIRE(got == expected);
                PURR_REQUIRE(base == expected);
                PURR_REQUIRE(memcmp(was_a, now_buf, (size_t)rows * 4u) == 0);
                PURR_REQUIRE(memcmp(was_b, now_buf, (size_t)rows * 4u) == 0);
                // Sentinel past `rows` must stay untouched.
                PURR_REQUIRE(was_a[rows] == init_buf[rows]);
                PURR_REQUIRE(was_b[rows] == init_buf[rows]);
            }
        }
    }
}
