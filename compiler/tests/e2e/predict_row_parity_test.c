#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/predict_rows.h"
#include "purr_test.h"

static uint64_t rng_next(uint64_t *s)
{
    uint64_t x = *s;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return *s = x;
}

static float rng_coord(uint64_t *s, const double ref_lo, const double ref_hi)
{
    const uint64_t r = rng_next(s);
    const unsigned kind = (unsigned)(r & 31u);
    if (kind == 0u) return (float)ref_lo;
    if (kind == 1u) return (float)ref_hi;
    if (kind == 2u) return nextafterf((float)ref_lo, -INFINITY);
    if (kind == 3u) return nextafterf((float)ref_hi, INFINITY);
    if (kind == 4u) return NAN;
    if (kind == 5u) return INFINITY;
    if (kind == 6u) return -INFINITY;
    return (float)((int32_t)((r >> 8) % 2001u) - 1000) * 0.25f;
}

static bool players_equal(const purr_player_set *a, const purr_player_set *b)
{
    return memcmp(a, b, sizeof *a) == 0;
}

// Reference purr_predict_row decision computed from scratch for each live entity,
// holding the whole-chunk lane loops (purr_predict_far_box_f32,
// purr_predict_far_owned_col, purr_predict_far_all) to exact parity.
static void verify_world_parity(purr_world *w, const purr_player_id player)
{
    purr_player_set near = {0};
    const bool any = purr_game_api.predict_far(w, player, &near);

#ifndef OWNED
    double lo[3] = {0.0, 0.0, 0.0}, hi[3] = {0.0, 0.0, 0.0};
    uint32_t owned = 0u;
    for (uint32_t i = 0u; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_is_null(e) || !purr_has_Owner(w, e)) continue;
        if (!purr_player_equal(purr_get_Owner(w, e).player, player)) continue;
        double p[3] = {0.0, 0.0, 0.0};
        bool placed = false;
        if (purr_has_Pos3(w, e)) {
            const Pos3 v = purr_get_Pos3(w, e);
            p[0] = (double)v.at.x; p[1] = (double)v.at.y; p[2] = (double)v.at.z;
            placed = true;
        } else if (purr_has_Pos2(w, e)) {
            const Pos2 v = purr_get_Pos2(w, e);
            p[0] = (double)v.at.x; p[1] = (double)v.at.y; p[2] = 0.0;
            placed = true;
        }
        if (!placed) continue;
        for (uint32_t k = 0u; k < 3u; k++) {
            if (!owned || p[k] < lo[k]) lo[k] = p[k];
            if (!owned || p[k] > hi[k]) hi[k] = p[k];
        }
        owned++;
    }
    for (uint32_t k = 0u; k < 3u; k++) {
        lo[k] -= 25.0;
        hi[k] += 25.0;
    }
#endif

    purr_player_set want_near = {0};
    bool want_any = false;
    for (uint32_t i = 0u; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_is_null(e)) continue;
        const bool has_p3 = purr_has_Pos3(w, e), has_p2 = purr_has_Pos2(w, e), has_tag = purr_has_Tag(w, e);
        if (!has_p3 && !has_p2 && !has_tag) continue;

        bool want_far = false;
#ifdef OWNED
        want_far = !(purr_has_Owner(w, e) && purr_player_equal(purr_get_Owner(w, e).player, player));
#else
        if (owned && (has_p3 || has_p2)) {
            double p[3] = {0.0, 0.0, 0.0};
            if (has_p3) {
                const Pos3 v = purr_get_Pos3(w, e);
                p[0] = (double)v.at.x; p[1] = (double)v.at.y; p[2] = (double)v.at.z;
            } else {
                const Pos2 v = purr_get_Pos2(w, e);
                p[0] = (double)v.at.x; p[1] = (double)v.at.y; p[2] = 0.0;
            }
            for (uint32_t k = 0u; k < 3u; k++) want_far |= !(p[k] >= lo[k] && p[k] <= hi[k]);
        }
#endif
        want_any |= want_far;
        if (!want_far && purr_has_Owner(w, e)) {
            const int32_t who = purr_player_index(purr_get_Owner(w, e).player);
            if (who >= 0) purr_players_add(&want_near, (uint32_t)who);
        }
        PURR_REQUIRE(purr_has_purr_far(w, e) == want_far);
    }
    PURR_REQUIRE(players_equal(&near, &want_near));
#ifdef OWNED
    PURR_REQUIRE(any);
    (void)want_any;
#else
    PURR_REQUIRE(any == want_any);
#endif
}

PURR_TEST(predict_row_parity_random)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w); // Run EarlySpawned Setup

    uint64_t seed = 0x9E3779B97F4A7C15ull;
    // Test multiple rounds: first whole chunks, then with random holes, then mutated again.
    for (int round = 0; round < 4; round++) {
        for (uint32_t i = 0u; i < purr_entity_slots_used(&w.entities); i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (purr_entity_is_null(e)) continue;
            const bool kill = (round == 1) && ((rng_next(&seed) & 7u) == 0u);
            const bool has_own = purr_has_Owner(&w, e);
            if (has_own) {
                const uint32_t p = (uint32_t)(rng_next(&seed) % 5u); // Player 5 owns 0 entities
                purr_set_Owner(&w, e, (Owner){.player = purr_player_from_index((int32_t)p)});
            }
            if (purr_has_Pos3(&w, e)) {
                Pos3 v = {
                    .at = has_own
                        ? (purr_float3){(float)((int32_t)(rng_next(&seed) % 81u) - 40),
                                        (float)((int32_t)(rng_next(&seed) % 81u) - 40),
                                        (float)((int32_t)(rng_next(&seed) % 81u) - 40)}
                        : (purr_float3){rng_coord(&seed, -65.0, 65.0),
                                        rng_coord(&seed, -65.0, 65.0),
                                        rng_coord(&seed, -65.0, 65.0)},
                    .dead = kill,
                };
                purr_set_Pos3(&w, e, v);
            } else if (purr_has_Pos2(&w, e)) {
                Pos2 v = {
                    .at = has_own
                        ? (purr_float2){(float)((int32_t)(rng_next(&seed) % 81u) - 40),
                                        (float)((int32_t)(rng_next(&seed) % 81u) - 40)}
                        : (purr_float2){rng_coord(&seed, -65.0, 65.0),
                                        rng_coord(&seed, -65.0, 65.0)},
                    .dead = kill,
                };
                purr_set_Pos2(&w, e, v);
            } else if (purr_has_Tag(&w, e)) {
                Tag t = purr_get_Tag(&w, e);
                t.dead = kill;
                purr_set_Tag(&w, e, t);
            }
        }
        if (round == 1) purr_world_tick(&w); // Creates holes across chunks

        // Check players with many owned rows and a player owning nothing (player 5).
        for (int p = 0; p < 6; p++) {
            verify_world_parity(&w, purr_player_from_index(p));
            // Calling twice tests unchanged-page skip when tags already match.
            verify_world_parity(&w, purr_player_from_index(p));
        }
    }
    purr_world_free(&w);
}

// Direct parity test for sparse Owner columns + purr_predict_arch_flags on random tables.
PURR_TEST(predict_row_parity_sparse_direct)
{
    static const uint32_t sizes[] = {sizeof(purr_entity), 1u, 4u, 4u, 4u, 1u, sizeof(purr_player_id)};
    const purr_columns cols = {.count = 7u, .shift = 8u, .sizes = sizes};
    purr_table t = {0};
    purr_entities es = {0};
    uint64_t seed = 0xD1B54A32D192ED03ull;

    const uint32_t total = 700u; // 3 chunks (256 + 256 + 188)
    for (uint32_t i = 0u; i < total; i++) {
        const purr_entity e = purr_entity_create(&es);
        const uint32_t row = purr_table_add(&t, &cols);
        *(purr_entity *)purr_table_cell(&t, &cols, row, 0u) = e;
        purr_entity_set_location(&es, e, (purr_location){0u, row});
        *(uint8_t *)purr_table_cell(&t, &cols, row, 1u) = 0u;
        *(float *)purr_table_cell(&t, &cols, row, 2u) = rng_coord(&seed, -20.0, 20.0);
        *(float *)purr_table_cell(&t, &cols, row, 3u) = rng_coord(&seed, -20.0, 20.0);
        *(float *)purr_table_cell(&t, &cols, row, 4u) = rng_coord(&seed, -20.0, 20.0);
        *(uint8_t *)purr_table_cell(&t, &cols, row, 5u) = (uint8_t)((rng_next(&seed) & 3u) != 0u);
        *(purr_player_id *)purr_table_cell(&t, &cols, row, 6u) = purr_player_from_index((int32_t)(rng_next(&seed) % 4u));
    }
    // Knock random holes into chunks 0 and 2, leaving chunk 1 whole.
    for (uint32_t i = 0u; i < total; i++) {
        if (i >= 256u && i < 512u) continue;
        if ((rng_next(&seed) & 7u) == 0u) {
            const purr_entity e = *(const purr_entity *)purr_table_get(&t, &cols, i, 0u);
            purr_table_remove(&t, &cols, i, &es, 0u);
            purr_entity_destroy(&es, e);
        }
    }

    const purr_player_id me = purr_player_from_index(1);
    const double lo[3] = {-20.0, -20.0, -20.0}, hi[3] = {20.0, 20.0, 20.0};

    // 1. Sparse Owner with purr_predict_far_owned_col
    purr_player_set near = {0}, want_near = {0};
    const bool any_own = purr_predict_far_owned_col(&t, &cols, 1u, 6u, 5u, me, &near);
    bool want_any = false, want_has_near = false, want_has_far = false;
    for (uint32_t c = 0u; c < t.chunks; c++) {
        const uint32_t n = purr_table_rows(&t, cols.shift, c);
        const purr_entity *ent = purr_table_column(&t, &cols, c, 0u);
        const uint8_t *tags = purr_table_column(&t, &cols, c, 1u);
        const uint8_t *sp = purr_table_column(&t, &cols, c, 5u);
        const purr_player_id *own = purr_table_column(&t, &cols, c, 6u);
        for (uint32_t i = 0u; i < n; i++) {
            if (purr_row_gone(&ent[i])) continue;
            const bool is_far = !(sp[i] && purr_player_equal(own[i], me));
            want_any |= is_far;
            want_has_near |= !is_far;
            want_has_far |= is_far;
            if (!is_far && sp[i]) purr_players_add(&want_near, (uint32_t)purr_player_index(own[i]));
            PURR_REQUIRE((tags[i] != 0u) == is_far);
        }
    }
    PURR_REQUIRE(any_own == want_any);
    PURR_REQUIRE(players_equal(&near, &want_near));

    bool hn = false, hf = false;
    purr_predict_arch_flags(&t, &cols, 1u, true, &hn, &hf);
    PURR_REQUIRE(hn == want_has_near && hf == want_has_far);
    purr_predict_arch_flags(&t, &cols, 1u, false, &hn, &hf);
    PURR_REQUIRE(hn == want_has_near && !hf);

    // 2. Sparse Owner with purr_predict_far_box_f32 (3D and 2D, with and without `since`)
    for (uint32_t dims = 2u; dims <= 3u; dims++) {
        for (int with_since = 0; with_since < 2; with_since++) {
            // Assign birth clocks spanning before/at/after `since` and `clock - 1`, and random prior far tags
            const uint64_t since = with_since ? 10u : 0u;
            const uint64_t clock = with_since ? 14u : 0u;
            uint8_t prev_far[700] = {0};
            for (uint32_t c = 0u; c < t.chunks; c++) {
                const uint32_t n = purr_table_rows(&t, cols.shift, c);
                purr_entity *ent = purr_table_column_mut(&t, &cols, c, 0u);
                uint8_t *tags = purr_table_column_mut(&t, &cols, c, 1u);
                for (uint32_t i = 0u; i < n; i++) {
                    if (purr_row_gone(&ent[i])) continue;
                    const uint32_t row = (c << cols.shift) + i;
                    ent[i].birth = 8u + (rng_next(&seed) % 7u); // 8..14 covers <since, [since..clock-2], ==clock-1, >clock-1
                    tags[i] = (uint8_t)(rng_next(&seed) & 1u);
                    prev_far[row] = tags[i];
                }
            }
            memset(&near, 0, sizeof near);
            memset(&want_near, 0, sizeof want_near);
            const bool any_box = purr_predict_far_box_f32(&t, &cols, 1u, 2u, dims, 1u, lo, hi, since, clock, 6u, 5u, &near);
            want_any = false;
            for (uint32_t c = 0u; c < t.chunks; c++) {
                const uint32_t n = purr_table_rows(&t, cols.shift, c);
                const purr_entity *ent = purr_table_column(&t, &cols, c, 0u);
                const uint8_t *tags = purr_table_column(&t, &cols, c, 1u);
                const float *px = purr_table_column(&t, &cols, c, 2u);
                const float *py = purr_table_column(&t, &cols, c, 3u);
                const float *pz = purr_table_column(&t, &cols, c, 4u);
                const uint8_t *sp = purr_table_column(&t, &cols, c, 5u);
                const purr_player_id *own = purr_table_column(&t, &cols, c, 6u);
                for (uint32_t i = 0u; i < n; i++) {
                    if (purr_row_gone(&ent[i])) continue;
                    const uint32_t row = (c << cols.shift) + i;
                    const double x = (double)px[i], y = (double)py[i], z = dims >= 3u ? (double)pz[i] : 0.0;
                    const bool keep_born = since && ent[i].birth >= since && ent[i].birth + 1u < clock && !prev_far[row];
                    const bool is_far = !keep_born && !(x >= lo[0] && x <= hi[0] && y >= lo[1] && y <= hi[1] && z >= lo[2] && z <= hi[2]);
                    want_any |= is_far;
                    if (!is_far && sp[i]) purr_players_add(&want_near, (uint32_t)purr_player_index(own[i]));
                    PURR_REQUIRE((tags[i] != 0u) == is_far);
                }
            }
            PURR_REQUIRE(any_box == want_any);
            PURR_REQUIRE(players_equal(&near, &want_near));
        }
    }

    purr_table_free(&t, &cols);
    purr_entities_free(&es);
}

#ifndef OWNED
// End-to-end parity for predict_ahead: an unowned entity born near (birth >= q.clock, birth + 1 < w.clock,
// previously not purr_far) stays near even after moving outside predictionRange, matching purr_predict_row.
PURR_TEST(predict_ahead_flight_parity)
{
    static purr_world q, w;
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_tick(&q); // EarlySpawned Setup runs at confirmed clock
    const purr_player_id me = purr_player_from_index(0);

    purr_world_copy(&w, &q);
    // Advance two ticks so w->purr_identity_clock > q->purr_identity_clock + 1
    purr_world_tick(&w);
    purr_world_tick(&w);
    // Tag initial state, then give several unowned entities birth >= q.clock and move them beyond range
    purr_player_set near = {0};
    purr_game_api.predict_far(&w, me, &near);
    uint64_t seed = 0x51a7b04720261234ull;
    const uint32_t used = purr_entity_slots_used(&w.entities);
    uint8_t *was_far = calloc(used ? used : 1u, 1u);
    PURR_REQUIRE(was_far != NULL);
    for (uint32_t i = 0u; i < used; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_entity_is_null(e)) continue;
        if (purr_has_Owner(&w, e) && purr_player_equal(purr_get_Owner(&w, e).player, me)) {
            if (purr_has_Pos3(&w, e)) purr_set_Pos3(&w, e, (Pos3){.at = purr_f3(0.0f, 0.0f, 0.0f)});
            if (purr_has_Pos2(&w, e)) purr_set_Pos2(&w, e, (Pos2){.at = purr_f2(0.0f, 0.0f)});
            continue;
        }
        // Move non-owned entities far away (x = 200) and vary prior far tag
        if (purr_has_Pos3(&w, e)) purr_set_Pos3(&w, e, (Pos3){.at = purr_f3(200.0f, 0.0f, 0.0f)});
        if (purr_has_Pos2(&w, e)) purr_set_Pos2(&w, e, (Pos2){.at = purr_f2(200.0f, 0.0f)});
        was_far[i] = purr_has_purr_far(&w, e) ? 1u : 0u;
    }
    // Synthesize pending births (birth == q.clock, i.e., born near on tick q.clock, now flown to x=200)
    // by moving q.purr_identity_clock back before existing births, so half had was_far=0 and half was_far=1.
    w.entities.key_clock = q.purr_identity_clock;
    q.purr_identity_clock = 0u; // Every entity with birth >= 1 has birth >= since
    const uint64_t since = 1u;
    q.purr_identity_clock = since;
    w.entities.key_clock = since;
    PURR_REQUIRE(w.purr_identity_clock > since + 1u);

    memset(&near, 0, sizeof near);
    PURR_REQUIRE(purr_game_api.predict_ahead(&w, &q, me, &near));
    for (uint32_t i = 0u; i < used; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_entity_is_null(e)) continue;
        if (!purr_has_Pos3(&w, e) && !purr_has_Pos2(&w, e)) continue;
        if (purr_has_Owner(&w, e) && purr_player_equal(purr_get_Owner(&w, e).player, me)) {
            PURR_REQUIRE(!purr_has_purr_far(&w, e));
            continue;
        }
        const bool keep_born = e.birth >= since && e.birth + 1u < w.purr_identity_clock && !was_far[i];
        PURR_REQUIRE(purr_has_purr_far(&w, e) == !keep_born);
    }
    (void)seed;
    free(was_far);
    purr_world_free(&w);
    purr_world_free(&q);
}
#endif
