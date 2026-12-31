#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/predict_rows.h"
#include "purr_test.h"

extern bool purr_test_near_same_table(const purr_world *p, const purr_world *q, const purr_player_set *near,
                                      purr_player_id player);
extern bool purr_test_near_same_written(const purr_world *p, const purr_world *q, const purr_player_set *near,
                                        purr_player_id player);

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
                       int expect, const char *what, int kind)
{
    const bool got_table = purr_test_near_same_table(p, q, near, player);
    const bool got_written = purr_test_near_same_written(p, q, near, player);
    if (got_table != got_written) {
        printf("  MISMATCH %s kind=%d: table=%d written=%d\n", what, kind, (int)got_table, (int)got_written);
    }
    PURR_CHECK(got_table == got_written);
    if (expect >= 0) {
        if ((int)got_table != expect) {
            printf("  UNEXPECTED %s kind=%d: got=%d expect=%d\n", what, kind, (int)got_table, expect);
        }
        PURR_CHECK((int)got_table == expect);
    }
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

PURR_TEST(many_kinds_near_same_table_matches_written)
{
    purr_world base = {0}, p = {0}, q = {0};
    purr_world_init(&base, 1.0f / 60.0f);
    // Load Alt scene so Scene.Move works in-place without changing entities hash.
    base.Op = (Op){.kind = 11};
    purr_world_tick(&base);
    PURR_REQUIRE(!purr_entity_is_null(base.AltScene.scene));

    purr_entity near_e[256] = {0}, edge_e[256] = {0}, far_e[256] = {0};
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
        }
    }
    PURR_REQUIRE(arch_count >= 256u);
    PURR_REQUIRE(!purr_entity_is_null(hero0) && !purr_entity_is_null(hero1));
    for (int k = 0; k < 256; k++) {
        PURR_REQUIRE(!purr_entity_is_null(near_e[k]) && !purr_entity_is_null(edge_e[k]) && !purr_entity_is_null(far_e[k]));
    }

    const purr_player_id p0 = purr_player_from_index(0u);
    purr_player_set near = {0};

    // Identical tick: must be true in both, and entity tables must match so near_same walks archetypes directly.
    tick_pair(&base, &p, &q, p0, &near, (Op){0}, true);
    PURR_REQUIRE(purr_entities_hash(PURR_HASH_START, &p.entities) == purr_entities_hash(PURR_HASH_START, &q.entities));
    check_pair(&p, &q, &near, p0, 1, "identical", -1);

    // Exercise EVERY component across ALL 256 kinds (alternating cached and uncached rows_cache).
    for (int k = 0; k < 256; k++) {
        const bool keep_cache = (k & 1) == 0;
        // 1. Pad (first plain range, present on odd k)
        if (k & 1) {
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 1, .target = near_e[k], .val = 7}, keep_cache);
            check_pair(&p, &q, &near, p0, 0, "Pad near", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 1, .target = far_e[k], .val = 7}, keep_cache);
            check_pair(&p, &q, &near, p0, 1, "Pad far", k);
        }
        // 2. Stats (second plain range, present on all 256 kinds)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = near_e[k], .val = 5}, keep_cache);
        check_pair(&p, &q, &near, p0, 0, "Stats near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = far_e[k], .val = 5}, keep_cache);
        check_pair(&p, &q, &near, p0, 1, "Stats far", k);
        // 3. Unit (text-bearing non-plain component: numeric field + heap string)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 3, .target = near_e[k], .val = 3}, keep_cache);
        check_pair(&p, &q, &near, p0, 0, "Unit.heat near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 4, .target = near_e[k], .val = k}, keep_cache);
        check_pair(&p, &q, &near, p0, 0, "Unit.name near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 4, .target = far_e[k], .val = k}, keep_cache);
        check_pair(&p, &q, &near, p0, 1, "Unit.name far", k);
        // 4. Twin (padded non-plain component without text)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 6, .target = near_e[k], .val = 11}, keep_cache);
        check_pair(&p, &q, &near, p0, 0, "Twin near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 6, .target = far_e[k], .val = 11}, keep_cache);
        check_pair(&p, &q, &near, p0, 1, "Twin far", k);
        // 5. Muted (0-lane sparse tag)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 7, .target = near_e[k]}, keep_cache);
        check_pair(&p, &q, &near, p0, 0, "Muted near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 7, .target = far_e[k]}, keep_cache);
        check_pair(&p, &q, &near, p0, 1, "Muted far", k);
        // 6. Marked (sparse data component: value edit where present, presence toggle everywhere)
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 8, .target = near_e[k], .val = (k % 3 == 0) ? 9 : -1}, keep_cache);
        check_pair(&p, &q, &near, p0, 0, "Marked near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 8, .target = far_e[k], .val = (k % 3 == 0) ? 9 : -1}, keep_cache);
        check_pair(&p, &q, &near, p0, 1, "Marked far", k);
        // 7. Edge-waiting & non-waiting checks (on a stride covering all bit patterns)
        if ((k & 15) == 0 || (k & 15) == 1 || (k & 15) == 3) {
            if (k & 1) {
                tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 1, .target = edge_e[k], .val = 7}, keep_cache);
                check_pair(&p, &q, &near, p0, 1, "Pad edge waits", k);
            }
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = edge_e[k], .val = 5}, keep_cache);
            check_pair(&p, &q, &near, p0, 1, "Stats edge waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 6, .target = edge_e[k], .val = 11}, keep_cache);
            check_pair(&p, &q, &near, p0, 1, "Twin edge waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 5, .target = edge_e[k], .x = 24.1f}, keep_cache);
            check_pair(&p, &q, &near, p0, 0, "Unit.at edge too far", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 7, .target = edge_e[k]}, keep_cache);
            check_pair(&p, &q, &near, p0, 0, "Muted edge never waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 8, .target = edge_e[k], .val = -1}, keep_cache);
            check_pair(&p, &q, &near, p0, 0, "Marked presence edge never waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 12, .target = edge_e[k]}, keep_cache);
            check_pair(&p, &q, &near, p0, 0, "Scene edge never waits", k);
            tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 12, .target = far_e[k]}, keep_cache);
            check_pair(&p, &q, &near, p0, -1, "Scene far parity", k);
        }
    }

    // 8. Owner checks: far Hero given to Player 0 must return false; near Hero changed to Player 1 must return false.
    tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 9, .target = hero1, .owner = 0}, true);
    check_pair(&p, &q, &near, p0, 0, "Owner far given to me", -1);
    tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 9, .target = hero0, .owner = 1}, true);
    check_pair(&p, &q, &near, p0, 0, "Owner near changed", -1);

    // 9. Randomized fuzzing across all 256 kinds, plus a chunk-with-holes pass.
    uint64_t rng = UINT64_C(0x5a17beef12345678);
    for (int step = 0; step < 64; step++) {
        const int k = (int)rng_u32(&rng, 256u);
        const int band = (int)rng_u32(&rng, 3u);
        const purr_entity target = band == 0 ? near_e[k] : band == 1 ? edge_e[k] : far_e[k];
        const int opk = 1 + (int)rng_u32(&rng, 8u);
        Op op = {.kind = opk, .target = target, .val = (int32_t)(rng_u32(&rng, 5u) ? 3 : -1), .x = 23.6f + (float)rng_u32(&rng, 3u) * 0.4f};
        tick_pair(&base, &p, &q, p0, &near, op, (step & 1) == 0);
        check_pair(&p, &q, &near, p0, -1, "fuzz", k);
    }

    // Destroy far_e on 16 archetypes so those chunks have holes, then check near/edge mutations.
    for (int k = 0; k < 256; k += 16) {
        base.Op = (Op){.kind = 10, .target = far_e[k]};
        purr_world_tick(&base);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = near_e[k], .val = 5}, false);
        check_pair(&p, &q, &near, p0, 0, "holes Stats near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 6, .target = near_e[k], .val = 5}, true);
        check_pair(&p, &q, &near, p0, 0, "holes Twin near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 7, .target = near_e[k]}, false);
        check_pair(&p, &q, &near, p0, 0, "holes Muted near", k);
        tick_pair(&base, &p, &q, p0, &near, (Op){.kind = 2, .target = edge_e[k], .val = 5}, false);
        check_pair(&p, &q, &near, p0, 1, "holes Stats edge waits", k);
    }

    purr_world_free(&q);
    purr_world_free(&p);
    purr_world_free(&base);
}
