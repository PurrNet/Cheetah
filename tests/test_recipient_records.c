#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "recipient_delta.h"
#include "recipient_records.h"
#include "purr/net.h"
#include "purr_test.h"

typedef struct test_rec {
    uint32_t arch;
    uint8_t had;
    const uint8_t *now;
    uint32_t now_len;
    const uint8_t *was;
    uint32_t was_len;
} test_rec;

static void build_case(const uint8_t *now_sh, uint32_t now_sh_len, const uint8_t *was_sh, uint32_t was_sh_len,
                       const test_rec *recs, uint32_t count, const uint8_t *now_tail, uint32_t now_tail_len,
                       const uint8_t *was_tail, uint32_t was_tail_len, purr_writer *now, purr_writer *was,
                       purr_writer *pack_ends, purr_writer *unpack_ends)
{
    *now = *was = *pack_ends = *unpack_ends = (purr_writer){.grows = true};
    purr_write_u32(pack_ends, count);
    purr_write_bytes(now, now_sh, now_sh_len);
    purr_write_u32(pack_ends, now->size);
    for (uint32_t i = 0; i < count; i++) {
        purr_write_bytes(now, recs[i].now, recs[i].now_len);
        purr_write_u32(pack_ends, now->size);
        purr_write_u32(pack_ends, recs[i].arch);
        purr_write_u8(pack_ends, recs[i].had);
    }
    if (now_tail_len) purr_write_bytes(now, now_tail, now_tail_len);

    purr_write_bytes(was, was_sh, was_sh_len);
    purr_write_u32(pack_ends, was->size);
    purr_write_u32(unpack_ends, count);
    purr_write_u32(unpack_ends, was->size);
    for (uint32_t i = 0; i < count; i++) {
        purr_write_u32(unpack_ends, recs[i].arch);
        purr_write_u8(unpack_ends, recs[i].had);
        if (!recs[i].had) continue;
        purr_write_bytes(was, recs[i].was, recs[i].was_len);
        purr_write_u32(pack_ends, was->size);
        purr_write_u32(unpack_ends, was->size);
    }
    if (was_tail_len) purr_write_bytes(was, was_tail, was_tail_len);
}

static void check_round_trip(const purr_writer *now, const purr_writer *was,
                             const purr_writer *pack_ends, const purr_writer *unpack_ends,
                             bool check_all_cuts, uint32_t *out_packed)
{
    uint32_t packed_size = 0;
    uint8_t *packed = purr_recipient_records_pack(now->data, now->size, was->data, was->size,
                                                  pack_ends->data, pack_ends->size, &packed_size);
    PURR_REQUIRE(packed && packed_size >= 4u);
    if (out_packed) *out_packed = packed_size;
    uint8_t *out = malloc(now->size);
    PURR_REQUIRE(out);
    memset(out, 0xA5, now->size);
    PURR_CHECK(purr_recipient_records_unpack(out, now->size, was->data, was->size,
                                             unpack_ends->data, unpack_ends->size, packed, packed_size));
    PURR_CHECK(memcmp(out, now->data, now->size) == 0);

    // Every truncated length must fail cleanly without overreading.
    if (check_all_cuts) {
        for (uint32_t cut = 0; cut < packed_size; cut++) {
            uint8_t *shortened = malloc(cut ? cut : 1u);
            PURR_REQUIRE(shortened);
            if (cut) memcpy(shortened, packed, cut);
            PURR_CHECK(!purr_recipient_records_unpack(out, now->size, was->data, was->size,
                                                      unpack_ends->data, unpack_ends->size, shortened, cut));
            free(shortened);
        }
    }

    // Trailing byte must be rejected.
    uint8_t *trailing = malloc((size_t)packed_size + 1u);
    PURR_REQUIRE(trailing);
    memcpy(trailing, packed, packed_size);
    trailing[packed_size] = 0;
    PURR_CHECK(!purr_recipient_records_unpack(out, now->size, was->data, was->size,
                                              unpack_ends->data, unpack_ends->size, trailing, packed_size + 1u));
    free(trailing);

    // Wrong total `now_size` must be rejected (size sum != now_size).
    if (now->size > 1u) {
        PURR_CHECK(!purr_recipient_records_unpack(out, now->size - 1u, was->data, was->size,
                                                  unpack_ends->data, unpack_ends->size, packed, packed_size));
    }
    if (now->size < PURR_RECIPIENT_RECORDS_MAX) {
        uint8_t *bigger = malloc((size_t)now->size + 1u);
        PURR_REQUIRE(bigger);
        PURR_CHECK(!purr_recipient_records_unpack(bigger, now->size + 1u, was->data, was->size,
                                                  unpack_ends->data, unpack_ends->size, packed, packed_size));
        free(bigger);
    }

    free(out);
    free(packed);
}

PURR_TEST(recipient_records_round_trips_mixed_records_and_tails)
{
    uint8_t sh_was[96], sh_now[96];
    for (uint32_t i = 0; i < sizeof sh_was; i++) sh_was[i] = (uint8_t)(i * 7u + 3u);
    memcpy(sh_now, sh_was, sizeof sh_now);
    sh_now[8] += 2u;
    sh_now[40] ^= 0x15u;

    // 1. Shared-only (0 records), same and different lengths.
    purr_writer now, was, pe, ue;
    uint32_t sh_packed = 0;
    build_case(sh_now, sizeof sh_now, sh_was, sizeof sh_was, NULL, 0, NULL, 0, NULL, 0, &now, &was, &pe, &ue);
    check_round_trip(&now, &was, &pe, &ue, true, &sh_packed);
    PURR_CHECK(sh_packed < 32u);
    free(now.data); free(was.data); free(pe.data); free(ue.data);

    build_case(sh_now, 40, sh_was, 64, NULL, 0, NULL, 0, NULL, 0, &now, &was, &pe, &ue);
    check_round_trip(&now, &was, &pe, &ue, true, NULL);
    free(now.data); free(was.data); free(pe.data); free(ue.data);

    // 2. Changed + new records across archetypes, variable lengths, and unaligned fields.
    uint8_t w0[64], n0[64], w1[64], n1[64], n2[64], n3[64], n4[37], w5[29], n5[43];
    for (uint32_t i = 0; i < 64u; i++) {
        w0[i] = (uint8_t)(0x20u + i);
        w1[i] = (uint8_t)(0x20u + i + (i == 5u ? 3u : 0u));
    }
    memcpy(n0, w0, 64u); n0[11] += 1u; n0[12] += 4u;
    memcpy(n1, w1, 64u); n1[11] += 2u; n1[12] += 3u;
    memcpy(n2, n1, 64u); n2[11] += 5u; n2[19] ^= 0x07u; // New arch 0 predicts against n1 (had).
    memcpy(n3, n2, 64u); n3[11] += 1u;                  // New arch 0 predicts against n2 (new).
    for (uint32_t i = 0; i < sizeof n4; i++) n4[i] = (uint8_t)(i ^ 0x55u); // New arch 1 with no prior ref.
    for (uint32_t i = 0; i < sizeof w5; i++) w5[i] = (uint8_t)(i * 3u);
    memcpy(n5, w5, sizeof w5);
    for (uint32_t i = sizeof w5; i < sizeof n5; i++) n5[i] = (uint8_t)(0x80u + i);

    const test_rec recs[] = {
        {.arch = 0, .had = 1, .now = n0, .now_len = sizeof n0, .was = w0, .was_len = sizeof w0},
        {.arch = 0, .had = 1, .now = n1, .now_len = sizeof n1, .was = w1, .was_len = sizeof w1},
        {.arch = 2, .had = 1, .now = n5, .now_len = sizeof n5, .was = w5, .was_len = sizeof w5},
        {.arch = 0, .had = 0, .now = n2, .now_len = sizeof n2},
        {.arch = 0, .had = 0, .now = n3, .now_len = sizeof n3},
        {.arch = 1, .had = 0, .now = n4, .now_len = sizeof n4},
    };
    uint32_t mixed_packed = 0;
    build_case(sh_now, sizeof sh_now, sh_was, sizeof sh_was, recs, 6u, NULL, 0, NULL, 0, &now, &was, &pe, &ue);
    check_round_trip(&now, &was, &pe, &ue, true, &mixed_packed);
    PURR_CHECK(mixed_packed < now.size / 2u);
    free(now.data); free(was.data); free(pe.data); free(ue.data);

    // 3. Trailing tail (hierarchy/waits): same, modified, and now-only tail.
    const uint8_t tail_was[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    const uint8_t tail_now[] = {1, 2, 3, 99, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14};
    build_case(sh_now, sizeof sh_now, sh_was, sizeof sh_was, recs, 6u, tail_was, sizeof tail_was,
               tail_was, sizeof tail_was, &now, &was, &pe, &ue);
    check_round_trip(&now, &was, &pe, &ue, true, NULL);
    free(now.data); free(was.data); free(pe.data); free(ue.data);

    build_case(sh_now, sizeof sh_now, sh_was, sizeof sh_was, recs, 6u, tail_now, sizeof tail_now,
               tail_was, sizeof tail_was, &now, &was, &pe, &ue);
    check_round_trip(&now, &was, &pe, &ue, true, NULL);
    free(now.data); free(was.data); free(pe.data); free(ue.data);

    build_case(sh_now, sizeof sh_now, sh_was, sizeof sh_was, recs, 6u, tail_now, sizeof tail_now,
               NULL, 0, &now, &was, &pe, &ue);
    check_round_trip(&now, &was, &pe, &ue, true, NULL);
    free(now.data); free(was.data); free(pe.data); free(ue.data);
}

PURR_TEST(recipient_records_handles_cap_eviction_and_rejects_malformed)
{
    // Cap: exact PURR_RECIPIENT_RECORDS_MAX succeeds; +1 is rejected.
    uint8_t *big = calloc(PURR_RECIPIENT_RECORDS_MAX + 1u, 1u);
    PURR_REQUIRE(big);
    for (uint32_t i = 0; i < PURR_RECIPIENT_RECORDS_MAX; i++) big[i] = (uint8_t)(i & 31u);
    purr_writer now, was, pe, ue;
    build_case(big, PURR_RECIPIENT_RECORDS_MAX, big, PURR_RECIPIENT_RECORDS_MAX, NULL, 0, NULL, 0, NULL, 0,
               &now, &was, &pe, &ue);
    check_round_trip(&now, &was, &pe, &ue, false, NULL);
    free(now.data); free(was.data); free(pe.data); free(ue.data);

    uint32_t size = 0;
    build_case(big, PURR_RECIPIENT_RECORDS_MAX + 1u, big, PURR_RECIPIENT_RECORDS_MAX + 1u, NULL, 0, NULL, 0, NULL, 0,
               &now, &was, &pe, &ue);
    PURR_CHECK(!purr_recipient_records_pack(now.data, now.size, was.data, was.size, pe.data, pe.size, &size));
    PURR_CHECK(!purr_recipient_records_unpack(big, PURR_RECIPIENT_RECORDS_MAX + 1u, was.data, was.size,
                                              ue.data, ue.size, big, 8u));
    free(now.data); free(was.data); free(pe.data); free(ue.data);
    free(big);

    // More than 64 distinct archetypes (including huge IDs) stay in lockstep across slot evictions.
    uint8_t sh[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t payloads[80][16];
    test_rec many[80];
    for (uint32_t i = 0; i < 80u; i++) {
        for (uint32_t j = 0; j < 16u; j++) payloads[i][j] = (uint8_t)(i + j * 3u);
        many[i] = (test_rec){
            .arch = i < 70u ? i * 17u + 1000u : (i - 70u) * 17u + 1000u,
            .had = (uint8_t)(i & 1u),
            .now = payloads[i], .now_len = 16u,
            .was = payloads[i], .was_len = 16u,
        };
    }
    build_case(sh, sizeof sh, sh, sizeof sh, many, 80u, NULL, 0, NULL, 0, &now, &was, &pe, &ue);
    check_round_trip(&now, &was, &pe, &ue, false, NULL);

    // Malformed ends & hostile corrupted bitstreams never crash and fail cleanly.
    uint8_t *packed = purr_recipient_records_pack(now.data, now.size, was.data, was.size, pe.data, pe.size, &size);
    PURR_REQUIRE(packed);
    uint8_t *out = malloc(now.size);
    PURR_REQUIRE(out);
    PURR_CHECK(!purr_recipient_records_unpack(out, now.size, was.data, was.size, ue.data, ue.size - 1u, packed, size));
    PURR_CHECK(!purr_recipient_records_unpack(out, now.size, was.data, was.size, ue.data, 0u, packed, size));
    PURR_CHECK(!purr_recipient_records_unpack(out, now.size, was.data, was.size, NULL, 0u, packed, size));
    PURR_CHECK(!purr_recipient_records_unpack(out, now.size, was.data, was.size, ue.data, ue.size, packed, 3u));

    // Bit flips across the packed stream must either fail or produce different bytes (never silent OOB).
    uint32_t caught = 0;
    for (uint32_t i = 0; i < size; i++) {
        packed[i] ^= 0x80u;
        const bool ok = purr_recipient_records_unpack(out, now.size, was.data, was.size, ue.data, ue.size, packed, size);
        if (!ok || memcmp(out, now.data, now.size) != 0) caught++;
        packed[i] ^= 0x80u;
    }
    PURR_CHECK(caught >= size - 4u);

    // Random garbage buffers of varying lengths must be rejected safely.
    uint32_t rng = 0x51A3C921u;
    uint8_t junk[64];
    for (uint32_t trial = 0; trial < 200u; trial++) {
        const uint32_t len = trial % sizeof junk;
        for (uint32_t j = 0; j < len; j++) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            junk[j] = (uint8_t)rng;
        }
        (void)purr_recipient_records_unpack(out, now.size, was.data, was.size, ue.data, ue.size, junk, len);
    }

    free(out);
    free(packed);
    free(now.data); free(was.data); free(pe.data); free(ue.data);
}

// A list that lost its first: every byte after it moved, so record by record nearly all of it differs, and the way that
// copies spans is the one to send. A list with one element changed takes a few bytes either way, and isn't packed twice
PURR_TEST(recipient_records_of_a_list_that_moved_are_packed_by_spans_too)
{
    enum { COUNT = 200 };
    uint32_t list[COUNT + 1u], changed[COUNT], seed = 7u;
    for (uint32_t i = 0; i <= COUNT; i++) list[i] = seed = seed * 1664525u + 1013904223u;
    memcpy(changed, list, sizeof changed);
    changed[COUNT / 2u] ^= 0x55u;
    for (uint32_t moved = 0; moved < 2u; moved++) {
        const test_rec rec = {.arch = 3u, .had = 1u, .now = (const uint8_t *)(moved ? list + 1 : changed),
                              .now_len = sizeof changed, .was = (const uint8_t *)list, .was_len = sizeof changed};
        const uint8_t head[4] = {1u, 0u, 0u, 0u};
        purr_writer now, was, pack_ends, unpack_ends;
        build_case(head, sizeof head, head, sizeof head, &rec, 1u, NULL, 0u, NULL, 0u, &now, &was, &pack_ends, &unpack_ends);
        uint32_t by_records = 0, by_spans = 0;
        check_round_trip(&now, &was, &pack_ends, &unpack_ends, false, &by_records);
        uint32_t *index = malloc(PURR_RECIPIENT_INDEX_BYTES);
        PURR_REQUIRE(index);
        uint8_t *spans = purr_recipient_delta_pack_raw(now.data, now.size, was.data, was.size, &by_spans, index);
        PURR_REQUIRE(spans);
        PURR_CHECK(purr_recipient_records_took_little(by_records, now.size) == (moved == 1u));
        PURR_CHECK(moved ? by_spans * 4u < by_records : by_records <= by_spans + 4u); // (Few bytes either way)
        free(spans);
        free(index);
        free(now.data);
        free(was.data);
        free(pack_ends.data);
        free(unpack_ends.data);
    }
}
