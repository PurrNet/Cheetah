#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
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

static uint32_t rng_u32(uint64_t *s, uint32_t mod)
{
    return (uint32_t)(rng_next(s) % mod);
}

static void check_pair(const purr_world *p, const purr_world *q, const purr_player_set *near, purr_player_id player,
                       bool expect, const char *what, int kind)
{
    const bool got = purr_game_api.near_same(p, q, near, player);
    if (got != expect) {
        printf("  UNEXPECTED %s kind=%d: got=%d expect=%d\n", what, kind, (int)got, (int)expect);
    }
    PURR_CHECK(got == expect);
}

static void tick_pair(const purr_world *base, purr_world *p, purr_world *q, const purr_player_id p0,
                      purr_player_set *near, Op op, bool keep_cache)
{
    purr_world_copy(p, base);
    purr_world_copy(q, base);
    memset(near, 0, sizeof *near);
    purr_game_api.predict_far(p, p0, near);
    p->Op = (Op){0};
    purr_world_tick(p);
    if (!keep_cache && p->purr_rows_cache) {
        purr_rows_cache_free(p->purr_rows_cache);
        p->purr_rows_cache = NULL;
    }
    q->Op = op;
    purr_world_tick(q);
    q->Op = (Op){0};
}

// Expected near_same result by construction for ops 1..8 against band 0 (near),
// band 1 (edge at x=23.5, range=25 -> rim [22.5, 25], max drift 25/100=0.25),
// or band 2 (far at x=120).
static bool expected_for_op(const int k, const int band, const Op op)
{
    if (band == 2) return true;
    if (op.kind == 1 && !(k & 1)) return true; // Even kinds do not store Pad.
    if (band == 0) return false;
    // Edge band (x = 23.5): value-only edits wait; presence changes and >0.25 position drift do not.
    switch (op.kind) {
    case 1: case 2: case 3: case 4: case 6: return true;
    case 5: {
        const double dx = (double)op.x - 23.5;
        return op.x >= 22.5f && op.x <= 25.0f && dx * dx <= 0.25 * 0.25;
    }
    case 7: return false;
    case 8: return op.val >= 0 && (k % 3 == 0);
    default: return false;
    }
}

PURR_TEST(many_kinds_near_same_table)
{
    purr_world base = {0}, p = {0}, q = {0};
    purr_world_init(&base, 1.0f / 60.0f);
    // Advance one tick so Setup's births are older than key_clock + 1 and near_same takes the archetype loop.
    purr_world_tick(&base);

    purr_entity near_e[256] = {0}, edge_e[256] = {0}, far_e[256] = {0}, hole_e[256] = {0};
    purr_entity hero0 = {0}, hero1 = {0};
    bool seen_arch[1024] = {0};
    uint32_t arch_count = 0u;
    const uint32_t used = purr_entity_slots_used(&base.entities);
    for (uint32_t i = 0u; i < used; i++) {
        const purr_entity e = purr_entity_in_slot(&base.entities, i);
        if (purr_entity_is_null(e)) continue;
        const purr_location loc = purr_entity_location(&base.entities, e);
        if (loc.archetype < 1024u && !seen_arch[loc.archetype]) {
            seen_arch[loc.archetype] = true;
            arch_count++;
        }
        if (!purr_has_Unit(&base, e)) continue;
        const Unit u = purr_get_Unit(&base, e);
        if (u.id == 90000) hero0 = e;
        else if (u.id == 90001) hero1 = e;
        else if (u.id >= 0 && u.id < 256 * 4) {
            const int k = u.id / 4, band = u.id % 4;
            if (band == 0) near_e[k] = e;
            else if (band == 1) edge_e[k] = e;
            else if (band == 2) far_e[k] = e;
            else hole_e[k] = e;
        }
    }
    PURR_REQUIRE(arch_count >= 256u);
    PURR_REQUIRE(!purr_entity_is_null(hero0) && !purr_entity_is_null(hero1));
    for (int k = 0; k < 256; k++) {
        PURR_REQUIRE(!purr_entity_is_null(near_e[k]) && !purr_entity_is_null(edge_e[k])
                     && !purr_entity_is_null(far_e[k]) && !purr_entity_is_null(hole_e[k]));
    }

    const purr_player_id p0 = purr_player_from_index(0u);
    purr_player_set near = {0};

    // Identical tick: entity tables match and key_clock is behind identity_clock so near_same walks archetypes directly.
    tick_pair(&base, &p, &q, p0, &near, (Op){0}, true);
    PURR_REQUIRE(purr_entities_hash(PURR_HASH_START, &p.entities) == purr_entities_hash(PURR_HASH_START, &q.entities));
    PURR_REQUIRE(q.entities.key_clock + 1u != q.purr_identity_clock);
    check_pair(&p, &q, &near, p0, true, "identical", -1);

    // Exercise EVERY component across ALL 256 kinds (alternating cached and uncached rows_cache).
    for (int k = 0; k < 256; k++) {
        const bool keep_cache = (k & 1) == 0;
        // 1. Pad (first plain range, present on odd k)
        if (k & 1) {
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 1, .target = near_e[k], .val = 7}, keep_cache);
            check_pair(&p, &q, &near, p0, false, "Pad near", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 1, .target = far_e[k], .val = 7}, keep_cache);
            check_pair(&p, &q, &near, p0, true, "Pad far", k);
        }
        // 2. Stats (second plain range, present on all 256 kinds)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = near_e[k], .val = 5}, keep_cache);
        check_pair(&p, &q, &near, p0, false, "Stats near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = far_e[k], .val = 5}, keep_cache);
        check_pair(&p, &q, &near, p0, true, "Stats far", k);
        // 3. Unit (text-bearing non-plain component: numeric field + heap string)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 3, .target = near_e[k], .val = 3}, keep_cache);
        check_pair(&p, &q, &near, p0, false, "Unit.heat near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 4, .target = near_e[k], .val = k}, keep_cache);
        check_pair(&p, &q, &near, p0, false, "Unit.name near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 4, .target = far_e[k], .val = k}, keep_cache);
        check_pair(&p, &q, &near, p0, true, "Unit.name far", k);
        // 4. Twin (padded non-plain component without text)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 6, .target = near_e[k], .val = 11}, keep_cache);
        check_pair(&p, &q, &near, p0, false, "Twin near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 6, .target = far_e[k], .val = 11}, keep_cache);
        check_pair(&p, &q, &near, p0, true, "Twin far", k);
        // 5. Muted (0-lane sparse tag)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 7, .target = near_e[k]}, keep_cache);
        check_pair(&p, &q, &near, p0, false, "Muted near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 7, .target = far_e[k]}, keep_cache);
        check_pair(&p, &q, &near, p0, true, "Muted far", k);
        // 6. Marked (sparse data component: value edit where present, presence toggle everywhere)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 8, .target = near_e[k], .val = (k % 3 == 0) ? 9 : -1}, keep_cache);
        check_pair(&p, &q, &near, p0, false, "Marked near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 8, .target = far_e[k], .val = (k % 3 == 0) ? 9 : -1}, keep_cache);
        check_pair(&p, &q, &near, p0, true, "Marked far", k);
        // 7. Edge-waiting & scene-column checks across all bit patterns
        if ((k & 15) == 0 || (k & 15) == 1 || (k & 15) == 3) {
            if (k & 1) {
                tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 1, .target = edge_e[k], .val = 7}, keep_cache);
                check_pair(&p, &q, &near, p0, true, "Pad edge waits", k);
            }
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = edge_e[k], .val = 5}, keep_cache);
            check_pair(&p, &q, &near, p0, true, "Stats edge waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 6, .target = edge_e[k], .val = 11}, keep_cache);
            check_pair(&p, &q, &near, p0, true, "Twin edge waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 5, .target = edge_e[k], .x = 23.6f}, keep_cache);
            check_pair(&p, &q, &near, p0, true, "Unit.at edge within drift", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 5, .target = edge_e[k], .x = 24.1f}, keep_cache);
            check_pair(&p, &q, &near, p0, false, "Unit.at edge too far", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 7, .target = edge_e[k]}, keep_cache);
            check_pair(&p, &q, &near, p0, false, "Muted edge never waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 8, .target = edge_e[k], .val = -1}, keep_cache);
            check_pair(&p, &q, &near, p0, false, "Marked presence edge never waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 12, .target = near_e[k]}, keep_cache);
            check_pair(&p, &q, &near, p0, false, "Scene near", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 12, .target = edge_e[k]}, keep_cache);
            check_pair(&p, &q, &near, p0, false, "Scene edge never waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 12, .target = far_e[k]}, keep_cache);
            check_pair(&p, &q, &near, p0, true, "Scene far", k);
        }
    }

    // 8. Owner checks: far Hero given to Player 0 and near Hero changed to Player 1 must both return false.
    tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 9, .target = hero1, .owner = 0}, true);
    check_pair(&p, &q, &near, p0, false, "Owner far given to me", -1);
    tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 9, .target = hero0, .owner = 1}, true);
    check_pair(&p, &q, &near, p0, false, "Owner near changed", -1);

    // 9. Verify near_same actually looks up each kind's own cached rows plan (not another kind's or none).
    for (int k = 0; k < 256; k += 17) {
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = near_e[k], .val = 5}, true);
        PURR_REQUIRE(p.purr_rows_cache != NULL);
        const uint32_t arch = purr_entity_location(&p.entities, near_e[k]).archetype;
        purr_rows_plan *found = NULL;
        for (uint32_t pi = 0u; pi < p.purr_rows_cache->plans; pi++) {
            purr_rows_plan *pl = &p.purr_rows_cache->plan[pi];
            if (pl->archetype == arch && pl->filters == 1u && pl->chunks > 0u && pl->chunk[0].ready) {
                found = pl;
                break;
            }
        }
        PURR_REQUIRE(found != NULL);
        check_pair(&p, &q, &near, p0, false, "cached plan before zero", k);
        const uint32_t saved_pass = found->chunk[0].pass;
        found->chunk[0].pass = 0u;
        check_pair(&p, &q, &near, p0, true, "cached plan hit for kind", k);
        found->chunk[0].pass = saved_pass;
    }

    // 10. Randomized steps across all 256 kinds with exact expected answers by construction.
    uint64_t rng = UINT64_C(0x5a17beef12345678);
    for (int step = 0; step < 64; step++) {
        const int k = (int)rng_u32(&rng, 256u);
        const int band = (int)rng_u32(&rng, 3u);
        const purr_entity target = band == 0 ? near_e[k] : band == 1 ? edge_e[k] : far_e[k];
        const int opk = 1 + (int)rng_u32(&rng, 8u);
        Op op = {.kind = opk, .target = target, .val = (int32_t)(rng_u32(&rng, 5u) ? 3 : -1), .x = 23.6f + (float)rng_u32(&rng, 3u) * 0.4f};
        tick_pair(&base, &p, &q, p0, &near, op, (step & 1) == 0);
        check_pair(&p, &q, &near, p0, expected_for_op(k, band, op), "fuzz", k);
    }

    // 11. Holes with differing dead-slot bytes: destroy hole_e[k] (originally near, so far tag == 0) in both worlds,
    //     after mutating its Stats.hp in q only, then advance another tick so key_clock < identity_clock - 1.
    //     Holes must be skipped (near_same == true) both with and without rows_cache.
    for (int k = 0; k < 256; k += 16) {
        for (int cached = 0; cached < 2; cached++) {
            purr_world_copy(&p, &base);
            purr_world_copy(&q, &base);
            p.Op = (Op){.kind = 10, .target = hole_e[k]};
            purr_world_tick(&p);
            q.Op = (Op){.kind = 13, .target = hole_e[k], .val = 77};
            purr_world_tick(&q);
            memset(&near, 0, sizeof near);
            purr_game_api.predict_far(&p, p0, &near);
            p.Op = (Op){0};
            purr_world_tick(&p);
            if (!cached && p.purr_rows_cache) {
                purr_rows_cache_free(p.purr_rows_cache);
                p.purr_rows_cache = NULL;
            }
            q.Op = (Op){0};
            purr_world_tick(&q);
            PURR_REQUIRE(purr_entities_hash(PURR_HASH_START, &p.entities) == purr_entities_hash(PURR_HASH_START, &q.entities));
            PURR_REQUIRE(q.entities.key_clock + 1u != q.purr_identity_clock);
            if (k == 0) PURR_REQUIRE(!purr_table_whole(&p.arch1_Unit_Twin_Stats, 0u));
            check_pair(&p, &q, &near, p0, true, cached ? "hole differing dead bytes (cached)" : "hole differing dead bytes (uncached)", k);
        }
    }

    // Also verify near/edge mutations still work in chunks containing holes.
    for (int k = 0; k < 256; k += 16) {
        base.Op = (Op){.kind = 10, .target = far_e[k]};
        purr_world_tick(&base);
        purr_world_tick(&base);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = near_e[k], .val = 5}, false);
        check_pair(&p, &q, &near, p0, false, "holes Stats near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 6, .target = near_e[k], .val = 5}, true);
        check_pair(&p, &q, &near, p0, false, "holes Twin near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 7, .target = near_e[k]}, false);
        check_pair(&p, &q, &near, p0, false, "holes Muted near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = edge_e[k], .val = 5}, false);
        check_pair(&p, &q, &near, p0, true, "holes Stats edge waits", k);
    }

    purr_world_free(&q);
    purr_world_free(&p);
    purr_world_free(&base);
}
