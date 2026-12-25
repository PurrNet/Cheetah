#include <stdint.h>
#include <string.h>

#include "purr/net.h"
#include "purr_test.h"

// Varints in bits, as inputs pack ints: small numbers take little, every
// value comes back as it was, and bad input can't run on.

static uint32_t varint_bits(const uint32_t v)
{
    uint8_t data[8] = {0};
    purr_bits b = {data, sizeof data, 0, false};
    purr_bits_put_varint(&b, v);
    return b.bit;
}

PURR_TEST(bits_varints_are_short_for_small_numbers)
{
    PURR_CHECK(varint_bits(0) == 8);
    PURR_CHECK(varint_bits(127) == 8);
    PURR_CHECK(varint_bits(128) == 16);
    PURR_CHECK(varint_bits(16383) == 16);
    PURR_CHECK(varint_bits(16384) == 24);
    PURR_CHECK(varint_bits(UINT32_MAX) == 40);
    PURR_CHECK(varint_bits(purr_zigzag(-1)) == 8); // Small negative numbers too
    PURR_CHECK(varint_bits(purr_zigzag(-64)) == 8);
    PURR_CHECK(varint_bits(purr_zigzag(-65)) == 16);
}

PURR_TEST(bits_varints_come_back_as_they_were)
{
    static const uint32_t values[] = {0, 1, 127, 128, 255, 16383, 16384, 2097151, 2097152, 268435455, 268435456,
                                      0x7FFFFFFFu, 0x80000000u, UINT32_MAX};
    static const int32_t signs[] = {0, 1, -1, 63, -64, 64, -65, 1000, -1000, INT32_MAX, INT32_MIN};
    uint8_t data[256] = {0};
    purr_bits b = {data, sizeof data, 0, false};
    purr_bits_put_bool(&b, true); // Not on a byte boundary
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) purr_bits_put_varint(&b, values[i]);
    for (size_t i = 0; i < sizeof signs / sizeof signs[0]; i++) purr_bits_put_varint(&b, purr_zigzag(signs[i]));
    purr_bits_put_changed_varint(&b, 5, 5);
    purr_bits_put_changed_varint(&b, 300, 5);
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0 && !b.overflow);

    purr_bits r = {data, size, 0, false};
    PURR_CHECK(purr_bits_get_bool(&r));
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) PURR_CHECK(purr_bits_get_varint(&r) == values[i]);
    for (size_t i = 0; i < sizeof signs / sizeof signs[0]; i++) {
        PURR_CHECK(purr_unzigzag(purr_bits_get_varint(&r)) == signs[i]);
    }
    PURR_CHECK(!purr_bits_get_bool(&r)); // Unchanged: one bit
    PURR_CHECK(purr_bits_get_bool(&r) && purr_bits_get_varint(&r) == 300);
    PURR_CHECK(!r.overflow);
}

PURR_TEST(bits_varints_stop_on_bad_input)
{
    // Every group says another follows: reading takes five, and goes no further
    uint8_t data[16];
    for (int i = 0; i < 16; i++) data[i] = 0xFF;
    purr_bits r = {data, sizeof data, 0, false};
    (void)purr_bits_get_varint(&r);
    PURR_CHECK(r.bit == 40 && !r.overflow);

    // Cut short: past the end, as any read there
    purr_bits cut = {data, 2, 0, false};
    PURR_CHECK(purr_bits_get_varint(&cut) == 0 || cut.overflow);
    PURR_CHECK(cut.overflow);
}

// Deltas from the value before: ints by how much they moved, floats by their
// XOR with what they were. Both come back bit for bit, whatever the values.

static uint32_t difference_bits(const uint32_t now, const uint32_t was)
{
    uint8_t data[8] = {0};
    purr_bits b = {data, sizeof data, 0, false};
    purr_bits_put_changed_difference(&b, now, was);
    return b.bit;
}

static uint32_t xor_bits(const float now, const float was)
{
    uint8_t data[8] = {0};
    purr_bits b = {data, sizeof data, 0, false};
    purr_bits_put_changed_xor(&b, purr_f32_bits(now), purr_f32_bits(was));
    return b.bit;
}

PURR_TEST(bits_deltas_are_short_for_small_changes)
{
    PURR_CHECK(difference_bits(7, 7) == 1);
    PURR_CHECK(difference_bits(1000001, 1000000) == 4); // +1: 4 bits
    PURR_CHECK(difference_bits(1000002, 1000000) == 4); // +2: 4 bits
    PURR_CHECK(difference_bits(999999, 1000000) == 4);  // -1: 4 bits
    PURR_CHECK(difference_bits(999998, 1000000) == 4);  // -2: 4 bits
    PURR_CHECK(difference_bits(1000003, 1000000) == 7);  // +3: bucket m=1 (stride-2, k=2)
    PURR_CHECK(difference_bits((uint32_t)-5, 3) == 7);   // -8: bucket m=1
    PURR_CHECK(difference_bits(1000010, 1000000) == 7);  // +10: top of bucket m=1
    PURR_CHECK(difference_bits(1000011, 1000000) == 10); // +11: bucket m=2
    PURR_CHECK(difference_bits(1000042, 1000000) == 10); // +42: top of bucket m=2
    PURR_CHECK(difference_bits(1000043, 1000000) == 13); // +43: bucket m=3
    PURR_CHECK(difference_bits(1000170, 1000000) == 13); // +170: top of bucket m=3
    PURR_CHECK(difference_bits(1000171, 1000000) == 16); // +171: bucket m=4
    PURR_CHECK(difference_bits((uint32_t)INT32_MIN, 0) == 42); // Escape: 1 + 9 + 32
    PURR_CHECK(difference_bits((uint32_t)INT32_MIN, (uint32_t)INT32_MAX) == 4); // Wraps around (+1)
    PURR_CHECK(xor_bits(1.5f, 1.5f) == 1);
    PURR_CHECK(xor_bits(1.0f, 0.5f) == 2 + 10 + 1);  // Only the exponent's last bit
    PURR_CHECK(xor_bits(-1.0f, 1.0f) == 2 + 10 + 1); // Only the sign
    PURR_CHECK(xor_bits(0.1f, 0.7f) == 2 + 32);      // Nothing in common: its own bits
}

PURR_TEST(bits_deltas_come_back_as_they_were)
{
    static const uint32_t ints[] = {0, 1, (uint32_t)-1, 127, 128, 1000000, 0x7FFFFFFFu, 0x80000000u, UINT32_MAX};
    static const uint32_t floats[] = {
        0x00000000u, 0x80000000u, // 0 and -0
        0x3F800000u, 0xBF800000u, 0x3F800001u, 0x7F7FFFFFu, // 1, -1, just past 1, the largest
        0x00000001u, 0x007FFFFFu, // Denormals
        0x7F800000u, 0xFF800000u, 0x7FC00000u, 0x7FA00001u, 0xFFFFFFFFu, // Infinities and NaNs
    };
    const size_t n_ints = sizeof ints / sizeof ints[0];
    const size_t n_floats = sizeof floats / sizeof floats[0];
    uint8_t data[2048] = {0};
    purr_bits b = {data, sizeof data, 0, false};
    purr_bits_put_bool(&b, true); // Not on a byte boundary
    for (size_t i = 0; i < n_ints; i++) {
        for (size_t j = 0; j < n_ints; j++) purr_bits_put_changed_difference(&b, ints[i], ints[j]);
    }
    for (size_t i = 0; i < n_floats; i++) {
        for (size_t j = 0; j < n_floats; j++) purr_bits_put_changed_xor(&b, floats[i], floats[j]);
    }
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0 && !b.overflow);

    purr_bits r = {data, size, 0, false};
    PURR_CHECK(purr_bits_get_bool(&r));
    for (size_t i = 0; i < n_ints; i++) {
        for (size_t j = 0; j < n_ints; j++) {
            const uint32_t got = purr_bits_get_bool(&r) ? purr_bits_get_difference(&r, ints[j]) : ints[j];
            PURR_CHECK(got == ints[i]);
        }
    }
    for (size_t i = 0; i < n_floats; i++) {
        for (size_t j = 0; j < n_floats; j++) {
            const uint32_t got = purr_bits_get_bool(&r) ? purr_bits_get_xor(&r, floats[j]) : floats[j];
            PURR_CHECK(got == floats[i]);
        }
    }
    PURR_CHECK(!r.overflow);
}

// 64-bit values (longs) the same way: varints of up to 10 groups, and deltas
// by how much they changed, every value back bit for bit.
PURR_TEST(bits_64_bit_varints_and_deltas_come_back_as_they_were)
{
    static const uint64_t values[] = {0, 1, 127, 128, 16383, 16384, 0xFFFFFFFFull, 0x100000000ull, 3000000000ull,
                                      0x7FFFFFFFFFFFFFFFull, 0x8000000000000000ull, UINT64_MAX};
    static const int64_t signs[] = {0, 1, -1, 63, -64, 64, -65, 3000000000LL, -3000000000LL, INT64_MAX, INT64_MIN};
    const size_t n = sizeof values / sizeof values[0];
    const size_t n_signs = sizeof signs / sizeof signs[0];
    uint8_t data[4096] = {0};
    purr_bits b = {data, sizeof data, 0, false};
    purr_bits_put_bool(&b, true); // Not on a byte boundary
    for (size_t i = 0; i < n; i++) purr_bits_put_varint64(&b, values[i]);
    for (size_t i = 0; i < n_signs; i++) purr_bits_put_varint64(&b, purr_zigzag64(signs[i]));
    for (size_t i = 0; i < n; i++) {
        for (size_t j = 0; j < n; j++) purr_bits_put_changed_difference64(&b, values[i], values[j]);
    }
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0 && !b.overflow);

    purr_bits r = {data, size, 0, false};
    PURR_CHECK(purr_bits_get_bool(&r));
    for (size_t i = 0; i < n; i++) PURR_CHECK(purr_bits_get_varint64(&r) == values[i]);
    for (size_t i = 0; i < n_signs; i++) PURR_CHECK(purr_unzigzag64(purr_bits_get_varint64(&r)) == signs[i]);
    for (size_t i = 0; i < n; i++) {
        for (size_t j = 0; j < n; j++) {
            const uint64_t got = purr_bits_get_bool(&r) ? purr_bits_get_difference64(&r, values[j]) : values[j];
            PURR_CHECK(got == values[i]);
        }
    }
    PURR_CHECK(!r.overflow);

    // Small values and small changes stay short, and the largest take 10 groups
    purr_bits s = {data, sizeof data, 0, false};
    purr_bits_put_varint64(&s, 100);
    PURR_CHECK(s.bit == 8);
    purr_bits_put_varint64(&s, UINT64_MAX);
    PURR_CHECK(s.bit == 88);
    purr_bits_put_changed_difference64(&s, 1000000000001ull, 1000000000000ull);
    PURR_CHECK(s.bit == 92);
    purr_bits_put_changed_difference64(&s, 1000000000003ull, 1000000000000ull);
    PURR_CHECK(s.bit == 102);
    // Bad input can't run on: a varint whose every group says more follows ends after 10
    uint8_t ones[16];
    memset(ones, 0xFF, sizeof ones);
    purr_bits bad = {ones, sizeof ones, 0, false};
    (void)purr_bits_get_varint64(&bad);
    PURR_CHECK(bad.bit == 80);
}

PURR_TEST(bits_float_deltas_come_back_for_any_bits)
{
    // Pairs of random bits, and pairs that differ in a few bits at random places
    uint8_t data[4096];
    uint64_t seed = 0x243F6A8885A308D3ull;
    for (int round = 0; round < 64; round++) {
        uint32_t nows[64], wases[64];
        for (int i = 0; i < 64; i++) {
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            const uint32_t was = (uint32_t)(seed >> 32);
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            const uint32_t noise = (uint32_t)(seed >> 32);
            const uint32_t mask = (uint32_t)i < 32 ? noise : noise & noise >> 7 & noise >> 13;
            wases[i] = was;
            nows[i] = was ^ (round & 1 ? mask : mask >> (uint32_t)(round % 31));
        }
        purr_bits b = {data, sizeof data, 0, false};
        for (int i = 0; i < 64; i++) purr_bits_put_changed_xor(&b, nows[i], wases[i]);
        const uint32_t size = purr_bits_end(&b);
        PURR_REQUIRE(size > 0 && !b.overflow);
        purr_bits r = {data, size, 0, false};
        for (int i = 0; i < 64; i++) {
            const uint32_t got = purr_bits_get_bool(&r) ? purr_bits_get_xor(&r, wases[i]) : wases[i];
            PURR_CHECK(got == nows[i]);
        }
        PURR_CHECK(!r.overflow);
    }
}

PURR_TEST(bits_float_deltas_refuse_a_window_past_the_end)
{
    // A window that starts at bit 30 and is 5 long: no float packs to it
    uint8_t data[8] = {0};
    purr_bits b = {data, sizeof data, 0, false};
    purr_bits_put_bool(&b, true);
    purr_bits_put(&b, 30, 5);
    purr_bits_put(&b, 4, 5);
    purr_bits_put(&b, 0x1F, 5);
    const uint32_t size = purr_bits_end(&b);
    purr_bits r = {data, size, 0, false};
    PURR_CHECK(purr_bits_get_xor(&r, 0x3F800000u) == 0x3F800000u);
    PURR_CHECK(r.overflow);
}

// The byte writer's 64-bit varint, which acknowledgements of ticks go as: every
// value back as it was, a byte for small ones, and bad input refused.
PURR_TEST(bits_byte_varints_of_64_bits_come_back_as_they_were)
{
    static const uint64_t values[] = {0, 1, 127, 128, 16383, 16384, 0xFFFFFFFFull, 0x100000000ull,
                                      0x7FFFFFFFFFFFFFFFull, 0x8000000000000000ull, UINT64_MAX};
    uint8_t data[128];
    purr_writer w = {data, sizeof data, 0, false, false};
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) purr_write_varint64(&w, values[i]);
    PURR_REQUIRE(!w.overflow);
    purr_reader r = {data, w.size, 0, false};
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) PURR_CHECK(purr_read_varint64(&r) == values[i]);
    PURR_CHECK(!r.failed && r.at == w.size);

    purr_writer small = {data, sizeof data, 0, false, false};
    purr_write_varint64(&small, 5);
    PURR_CHECK(small.size == 1);
    purr_write_varint64(&small, UINT64_MAX);
    PURR_CHECK(small.size == 11);

    uint8_t ones[16];
    memset(ones, 0xFF, sizeof ones); // Every byte says more follow, past 64 bits
    purr_reader bad = {ones, sizeof ones, 0, false};
    (void)purr_read_varint64(&bad);
    PURR_CHECK(bad.failed);
}

static uint32_t difference_k_bits(const uint32_t now, const uint32_t was, const uint32_t k)
{
    uint8_t data[8] = {0};
    purr_bits b = {data, sizeof data, 0, false};
    purr_bits_put_changed_difference_k(&b, now, was, k);
    PURR_CHECK(!b.overflow);
    return b.bit;
}

PURR_TEST(bits_difference_k_bucket_widths_and_cap)
{
    // k = 0: -1 takes 2 bits (changed + stop + 0 payload)
    PURR_CHECK(difference_k_bits(10, 10, 0) == 1);
    PURR_CHECK(difference_k_bits(9, 10, 0) == 2);
    PURR_CHECK(difference_k_bits(11, 10, 0) == 5);
    // k = 7 (camera position): 1..64 -> 9 bits, 65..320 -> 12 bits, 321..1344 -> 15 bits
    PURR_CHECK(difference_k_bits(100, 100, 7) == 1);
    PURR_CHECK(difference_k_bits(164, 100, 7) == 9);
    PURR_CHECK(difference_k_bits(165, 100, 7) == 12);
    PURR_CHECK(difference_k_bits(420, 100, 7) == 12);
    PURR_CHECK(difference_k_bits(421, 100, 7) == 15);
    PURR_CHECK(difference_k_bits(1444, 100, 7) == 15);
    PURR_CHECK(difference_k_bits(1445, 100, 7) == 18);
    // Every k (including large k >= 29) stays <= 42 bits worst-case
    for (uint32_t k = 0; k <= 34; k++) {
        PURR_CHECK(difference_k_bits(0x80000000u, 0u, k) <= 42u);
        PURR_CHECK(difference_k_bits(0x7FFFFFFFu, 0u, k) <= 42u);
        PURR_CHECK(difference_k_bits(0u, 0x80000000u, k) <= 42u);
    }
    PURR_CHECK(difference_k_bits(0x80000000u, 0u, 29) == 33);
    PURR_CHECK(difference_k_bits(0x80000000u, 0u, 32) == 33);
}

PURR_TEST(bits_difference_k_round_trips_edge_and_random_pairs)
{
    static const uint32_t ks[] = {0, 1, 2, 5, 6, 7, 12, 13, 16, 28, 29, 32};
    static const uint32_t edges[] = {
        0u, 1u, 2u, 3u, 10u, 11u, 42u, 43u, 64u, 65u, 170u, 171u, 320u, 321u, 682u, 683u,
        1344u, 1345u, 174762u, 174763u, 174764u, 0x0FFFFFFFu, 0x7FFFFFFEu, 0x7FFFFFFFu,
        0x80000000u, 0x80000001u, 0xFFFFFFFDu, 0xFFFFFFFEu, 0xFFFFFFFFu,
    };
    const size_t nk = sizeof ks / sizeof ks[0];
    const size_t ne = sizeof edges / sizeof edges[0];
    uint8_t data[65536];

    // All pairs of edge values for every tested k, starting unaligned
    for (size_t ki = 0; ki < nk; ki++) {
        const uint32_t k = ks[ki];
        purr_bits b = {data, sizeof data, 0, false};
        purr_bits_put(&b, 5u, 3u); // Unaligned start
        for (size_t i = 0; i < ne; i++) {
            for (size_t j = 0; j < ne; j++) purr_bits_put_changed_difference_k(&b, edges[i], edges[j], k);
        }
        const uint32_t size = purr_bits_end(&b);
        PURR_REQUIRE(size > 0 && !b.overflow);

        purr_bits r = {data, size, 0, false};
        PURR_CHECK(purr_bits_get(&r, 3u) == 5u);
        for (size_t i = 0; i < ne; i++) {
            for (size_t j = 0; j < ne; j++) {
                const uint32_t got = purr_bits_get_bool(&r) ? purr_bits_get_difference_k(&r, edges[j], k) : edges[j];
                PURR_CHECK(got == edges[i]);
            }
        }
        PURR_CHECK(!r.overflow);
    }

    // Dense delta sweep [-2048, +2048] around 0, INT32_MAX, and UINT32_MAX
    static const uint32_t bases[] = {0u, 0x7FFFFFFFu, 0xFFFFFFFFu};
    static const uint32_t sweep_ks[] = {0, 2, 6, 7};
    for (size_t ki = 0; ki < sizeof sweep_ks / sizeof sweep_ks[0]; ki++) {
        const uint32_t k = sweep_ks[ki];
        for (size_t bi = 0; bi < sizeof bases / sizeof bases[0]; bi++) {
            const uint32_t was = bases[bi];
            purr_bits b = {data, sizeof data, 0, false};
            for (int32_t d = -2048; d <= 2048; d++) {
                purr_bits_put_changed_difference_k(&b, was + (uint32_t)d, was, k);
            }
            const uint32_t size = purr_bits_end(&b);
            PURR_REQUIRE(size > 0 && !b.overflow);
            purr_bits r = {data, size, 0, false};
            for (int32_t d = -2048; d <= 2048; d++) {
                const uint32_t got = purr_bits_get_bool(&r) ? purr_bits_get_difference_k(&r, was, k) : was;
                PURR_CHECK(got == was + (uint32_t)d);
            }
            PURR_CHECK(!r.overflow);
        }
    }

    // Fixed-seed random pairs across random k in 0..32 (including bucket-boundary deltas)
    uint64_t seed = 0xD1B54A32D192ED03ull;
    uint32_t nows[2048], wases[2048], rk[2048];
    for (int i = 0; i < 2048; i++) {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        wases[i] = (uint32_t)(seed >> 32);
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        const uint32_t raw = (uint32_t)(seed >> 32);
        const uint32_t shift = (uint32_t)(i % 32);
        nows[i] = (i & 3) == 0 ? raw : wases[i] + (raw >> shift);
        rk[i] = (uint32_t)(seed & 31u);
    }
    purr_bits b = {data, sizeof data, 0, false};
    for (int i = 0; i < 2048; i++) purr_bits_put_changed_difference_k(&b, nows[i], wases[i], rk[i]);
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0 && !b.overflow);
    purr_bits r = {data, size, 0, false};
    for (int i = 0; i < 2048; i++) {
        const uint32_t got = purr_bits_get_bool(&r) ? purr_bits_get_difference_k(&r, wases[i], rk[i]) : wases[i];
        PURR_CHECK(got == nows[i]);
    }
    PURR_CHECK(!r.overflow);
}

PURR_TEST(bits_difference_k_marks_overflow_on_truncated_or_malicious_input)
{
    static const uint32_t ks[] = {0, 2, 7, 14, 28, 29};
    static const uint32_t deltas[] = {1u, 10u, 200u, 5000u, 0x80000000u};

    // Every truncated byte length short of the encoded bits must set overflow.
    for (size_t ki = 0; ki < sizeof ks / sizeof ks[0]; ki++) {
        const uint32_t k = ks[ki];
        for (size_t di = 0; di < sizeof deltas / sizeof deltas[0]; di++) {
            uint8_t data[8] = {0};
            purr_bits w = {data, sizeof data, 0, false};
            purr_bits_put_changed_difference_k(&w, 1000u + deltas[di], 1000u, k);
            const uint32_t total_bits = w.bit;
            const uint32_t full_bytes = purr_bits_end(&w);
            PURR_REQUIRE(full_bytes > 0 && !w.overflow);

            // Cut at every shorter byte count
            for (uint32_t cut = 0; cut < full_bytes; cut++) {
                purr_bits r = {data, cut, 0, false};
                if (purr_bits_get_bool(&r)) (void)purr_bits_get_difference_k(&r, 1000u, k);
                PURR_CHECK(r.overflow);
            }
            // Shift into the last byte so exact bit-level truncation (1 bit short) also overflows
            const uint32_t pad = (8u - (total_bits % 8u)) % 8u;
            uint8_t shifted[16] = {0};
            purr_bits sw = {shifted, sizeof shifted, 0, false};
            purr_bits_put(&sw, 0u, pad + 1u); // Pushes the final bit into the next byte
            purr_bits_put_changed_difference_k(&sw, 1000u + deltas[di], 1000u, k);
            const uint32_t shifted_bytes = purr_bits_end(&sw);
            PURR_REQUIRE(shifted_bytes >= 2u);
            purr_bits sr = {shifted, shifted_bytes - 1u, 0, false};
            (void)purr_bits_get(&sr, pad + 1u);
            if (purr_bits_get_bool(&sr)) (void)purr_bits_get_difference_k(&sr, 1000u, k);
            PURR_CHECK(sr.overflow);
        }
    }

    // All-zero malicious stream: stops at max_m zeros + 32 raw bits, never loops forever.
    uint8_t zeros[16] = {0};
    for (size_t ki = 0; ki < sizeof ks / sizeof ks[0]; ki++) {
        const uint32_t k = ks[ki];
        purr_bits ok = {zeros, sizeof zeros, 0, false};
        (void)purr_bits_get_difference_k(&ok, 42u, k);
        PURR_CHECK(!ok.overflow && ok.bit <= 41u);

        // 4 bytes (32 bits) is always too short for escape when max_m >= 1
        purr_bits short_zero = {zeros, 4u, 0, false};
        (void)purr_bits_get_difference_k(&short_zero, 42u, k);
        if (k <= 28u) PURR_CHECK(short_zero.overflow);
        else PURR_CHECK(!short_zero.overflow && short_zero.bit == 32u);
    }

    // All-ones stream cut short before k payload bits finish
    uint8_t ones[16];
    memset(ones, 0xFF, sizeof ones);
    purr_bits short_one = {ones, 1u, 0, false};
    (void)purr_bits_get_difference_k(&short_one, 42u, 12u); // 1 stop bit + 12 payload bits > 8 bits
    PURR_CHECK(short_one.overflow);

    // Writer overflow when buffer is too small
    uint8_t tiny[2] = {0};
    purr_bits tw = {tiny, sizeof tiny, 0, false};
    purr_bits_put_changed_difference_k(&tw, 0x80000000u, 0u, 2u);
    PURR_CHECK(tw.overflow && purr_bits_end(&tw) == 0u);
}
