#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "game.h"
#include "purr_test.h"

static uint64_t rows_rng_next(uint64_t *s)
{
    uint64_t x = *s;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return *s = x;
}

static bool rows_beyond_x(const purr_world *w, purr_entity e, double lo, double hi, bool placed)
{
    if (!placed || !purr_has_Transform(w, e)) return false;
    const double x = (double)purr_get_Transform(w, e).localPosition.x;
    return !(x >= lo && x <= hi);
}

static void rows_own_bounds(const purr_world *w, purr_player_id me, double *lo_out, double *hi_out, bool *placed_out)
{
    double lo = 0.0, hi = 0.0;
    bool placed = false;
    for (uint32_t i = 0u; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_is_null(e) || !purr_has_Owner(w, e) || !purr_has_Transform(w, e)) continue;
        if (!purr_player_equal(purr_get_Owner(w, e).player, me)) continue;
        const double x = (double)purr_get_Transform(w, e).localPosition.x;
        if (!placed || x < lo) lo = x;
        if (!placed || x > hi) hi = x;
        placed = true;
    }
    *lo_out = lo - 10.0;
    *hi_out = hi + 10.0;
    *placed_out = placed;
}

static float rows_blend_x(const purr_world *cur, const purr_world *prev, float alpha, purr_entity e)
{
    float x = purr_get_Transform(cur, e).localPosition.x;
    if (prev && alpha < 1.0f && purr_has_Transform(prev, e)
        && purr_entity_snaps(&cur->entities, e) == purr_entity_snaps(&prev->entities, e)) {
        const float px = purr_get_Transform(prev, e).localPosition.x;
        x = px + (x - px) * alpha;
    }
    return x;
}

PURR_TEST(draw_pruned_rows)
{
    static purr_world before, after;
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    purr_world_init(&before, 1.0f / 60.0f);
    purr_world_copy(&after, &before);
    for (int i = 1; i <= 4; i++) {
        const purr_entity e = purr_entity_in_slot(&after.entities, i);
        Transform t = purr_get_Transform(&after, e);
        t.localPosition.x += i;
        purr_set_Transform(&after, e, t);
    }
    purr_local_correct(&local, &(purr_view_correction){.before = &before, .after = &after, .alpha = 1});
    for (int i = 1; i <= 4; i++) {
        // Pruning the first error moves the last into its row.
        purr_entity_snap(&after.entities, purr_entity_in_slot(&after.entities, i));
        local.Drawn.total = 0;
        purr_frame(&after, NULL, 1, NULL, NULL, 1, &local, &views);
        PURR_CHECK(local.Drawn.total == 6 + i * (i + 1) / 2);
    }
    purr_world_free(&after);
    purr_world_free(&before);
    purr_local_free(&local);
}

PURR_TEST(draw_rows_direct_random_parity)
{
    uint64_t rng = UINT64_C(0x70a57d4a11202699);
    const purr_player_id me = purr_player_from_index(0);

    for (uint32_t trial = 0u; trial < 80u; trial++) {
        purr_world vprev = {0}, verified = {0}, prev = {0}, w = {0};
        purr_local local = {0};
        purr_views views = {0};
        purr_local_init(&local);
        purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
        purr_world_init(&vprev, 1.0f / 60.0f);

        // Move some initial entities far away, keep player 0 near x=0..3
        for (uint32_t i = 1u; i <= 4u; i++) {
            const purr_entity e = purr_entity_in_slot(&vprev.entities, i);
            if (purr_entity_is_null(e)) continue;
            if (i >= 3u) {
                purr_set_Owner(&vprev, e, (Owner){.player = purr_player_from_index(1)});
                purr_set_Transform(&vprev, e, (Transform){.localPosition = purr_f3(40.0f + (float)i, 0.0f, 0.0f)});
            }
        }
        purr_world_tick(&vprev);

        // Verified advances a tick with shifted positions (and optional snaps)
        purr_world_copy(&verified, &vprev);
        for (uint32_t i = 0u; i < purr_entity_slots_used(&verified.entities); i++) {
            const purr_entity e = purr_entity_in_slot(&verified.entities, i);
            if (purr_entity_is_null(e) || !purr_has_Transform(&verified, e)) continue;
            Transform t = purr_get_Transform(&verified, e);
            t.localPosition.x += (float)(rows_rng_next(&rng) % 5u);
            purr_set_Transform(&verified, e, t);
            if ((rows_rng_next(&rng) % 7u) == 0u) purr_entity_snap(&verified.entities, e);
        }
        purr_world_tick(&verified);

        // Predicted branch: starts from verified (same_places when trial is even, split when odd)
        purr_world_copy(&prev, &verified);
        purr_player_set near = {0};
        purr_game_api.predict_far(&prev, me, &near);
        purr_world_tick(&prev);

        purr_world_copy(&w, &prev);
        for (uint32_t i = 0u; i < purr_entity_slots_used(&w.entities); i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (purr_entity_is_null(e) || !purr_has_Transform(&w, e)) continue;
            Transform t = purr_get_Transform(&w, e);
            if (!purr_has_purr_far(&w, e)) {
                t.localPosition.x += 0.5f * (float)(rows_rng_next(&rng) % 4u);
                purr_set_Transform(&w, e, t);
            }
        }
        if (trial & 1u) {
            // Destroy one entity and spawn a near + far entity in w so purr_draw_split is active
            const uint32_t victim_idx = 2u + (uint32_t)(rows_rng_next(&rng) % 3u);
            const purr_entity victim = purr_entity_in_slot(&w.entities, victim_idx);
            if (!purr_entity_is_null(victim)) {
                w.Op = (Op){.kind = 2, .target = victim};
                purr_world_tick(&w);
                purr_game_api.predict_born(&w, &prev, me, &near);
            }
            w.Op = (Op){.kind = 1, .x = (trial % 4u == 1u) ? 2.5f : 65.0f, .owner = 1};
        }
        purr_world_tick(&w);
        purr_game_api.predict_born(&w, &prev, me, &near);

        const float alpha = (trial % 3u == 0u) ? 1.0f : 0.5f;
        const float valpha = (trial % 4u == 0u) ? 1.0f : 0.25f;
        local.Drawn.total = 0.0f;
        purr_frame(&w, alpha < 1.0f ? &prev : NULL, alpha, &verified, valpha < 1.0f ? &vprev : NULL, valpha, &local, &views);

        // Independent exact reference matching purr_draw_members + view Look
        double q_lo = 0.0, q_hi = 0.0, w_lo = 0.0, w_hi = 0.0;
        bool q_placed = false, w_placed = false;
        rows_own_bounds(&verified, me, &q_lo, &q_hi, &q_placed);
        rows_own_bounds(&w, me, &w_lo, &w_hi, &w_placed);
        float expected = 0.0f;
        for (uint32_t i = 0u; i < purr_entity_slots_used(&w.entities); i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (purr_entity_is_null(e) || !purr_has_Transform(&w, e)) continue;
            if (purr_has_purr_far(&w, e)) continue;
            if (e.birth >= verified.purr_identity_clock && rows_beyond_x(&w, e, w_lo, w_hi, w_placed)) continue;
            expected += rows_blend_x(&w, alpha < 1.0f ? &prev : NULL, alpha, e);
        }
        for (uint32_t i = 0u; i < purr_entity_slots_used(&verified.entities); i++) {
            const purr_entity e = purr_entity_in_slot(&verified.entities, i);
            if (purr_entity_is_null(e) || !purr_has_Transform(&verified, e)) continue;
            const bool alive_w = purr_entity_slot_index(&w.entities, e) != UINT32_MAX;
            if (alive_w) {
                if (!purr_has_purr_far(&w, e)) continue;
            } else {
                if (!rows_beyond_x(&verified, e, q_lo, q_hi, q_placed)) continue;
            }
            expected += rows_blend_x(&verified, valpha < 1.0f ? &vprev : NULL, valpha, e);
        }
        PURR_REQUIRE(fabsf(local.Drawn.total - expected) < 1e-4f);

        purr_local_free(&local);
        purr_world_free(&w);
        purr_world_free(&prev);
        purr_world_free(&verified);
        purr_world_free(&vprev);
    }
}
