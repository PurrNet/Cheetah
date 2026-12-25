// What rewriting a per-entity system's own `mut` component to `world.Edit<T>(this, ...)` costs and saves
//
// Each pair compares a `mut` parameter against `world.Edit<T>(this, ...)` + `world.Get<T>(this)`:
//   - tower_light / tower_arena (Transform): purrc keeps writes to builtin Transform on one thread either way,
//     so rewriting `this.position` / `this.rotation` only adds World lookup cost.
//   - pusher_light / pusher_ownread (game component, light or reading own field): purrc's work rule still keeps
//     both on one thread.
//   - pusher_posread (game component, heavy work reading only Transform): `world.Edit<T>(this)` splits across
//     threads and matches one thread bit-for-bit.
//
// Run from a release build with PURR_OWN_EDIT_COSTS_TIME=1 (on a quiet machine) to print the interleaved timings.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr_test.h"
#ifdef PURR_OWN_EDIT_COSTS_THREADS
#include "purr/platform.h"
#endif

static uint64_t mix_bytes(uint64_t h, const void *data, const size_t size)
{
    for (size_t i = 0; i < size; i++) h = (h ^ ((const uint8_t *)data)[i]) * 0x100000001b3ull;
    return h;
}
#define MIX(h, v) mix_bytes((h), &(v), sizeof(v))

static uint64_t state_digest(const purr_world *w, const int shape)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e)) continue;
        if (shape == 1 || shape == 2) {
            if (purr_has_BumperA(w, e)) {
                const BumperA b = purr_get_BumperA(w, e);
                const Transform t = purr_get_Transform(w, e);
                h = MIX(h, b.kicks);
                h = MIX(h, t.localPosition);
            } else if ((shape == 1 && purr_has_TowerMut(w, e)) || (shape == 2 && purr_has_TowerEdit(w, e))) {
                const Transform t = purr_get_Transform(w, e);
                h = MIX(h, t.localRotation);
            }
        } else if (shape == 3 || shape == 4) {
            if (purr_has_BumperB(w, e)) {
                const BumperB b = purr_get_BumperB(w, e);
                const Transform t = purr_get_Transform(w, e);
                h = MIX(h, b.kicks);
                h = MIX(h, t.localPosition);
            } else if (shape == 3 && purr_has_ArenaMut(w, e)) {
                const ArenaMut a = purr_get_ArenaMut(w, e);
                const Transform t = purr_get_Transform(w, e);
                h = MIX(h, a.shots);
                h = MIX(h, t.localRotation);
            } else if (shape == 4 && purr_has_ArenaEdit(w, e)) {
                const ArenaEdit a = purr_get_ArenaEdit(w, e);
                const Transform t = purr_get_Transform(w, e);
                h = MIX(h, a.shots);
                h = MIX(h, t.localRotation);
            }
        } else if (shape == 5 && purr_has_PushLightMut(w, e)) {
            const PushLightMut p = purr_get_PushLightMut(w, e);
            h = MIX(h, p.kicks);
            h = MIX(h, p.own);
        } else if (shape == 6 && purr_has_PushLightEdit(w, e)) {
            const PushLightEdit p = purr_get_PushLightEdit(w, e);
            h = MIX(h, p.kicks);
            h = MIX(h, p.own);
        } else if (shape == 7 && purr_has_PushOwnMut(w, e)) {
            const PushOwnMut p = purr_get_PushOwnMut(w, e);
            h = MIX(h, p.kicks);
            h = MIX(h, p.own);
        } else if (shape == 8 && purr_has_PushOwnEdit(w, e)) {
            const PushOwnEdit p = purr_get_PushOwnEdit(w, e);
            h = MIX(h, p.kicks);
            h = MIX(h, p.own);
        } else if (shape == 9 && purr_has_PushPosMut(w, e)) {
            const PushPosMut p = purr_get_PushPosMut(w, e);
            h = MIX(h, p.kicks);
            h = MIX(h, p.own);
        } else if (shape == 10 && purr_has_PushPosEdit(w, e)) {
            const PushPosEdit p = purr_get_PushPosEdit(w, e);
            h = MIX(h, p.kicks);
            h = MIX(h, p.own);
        }
    }
    return h;
}

static uint64_t run_digest(const int shape, const int rows, const int targets, const int pad, const int ticks, const purr_jobs *jobs,
                           uint64_t *world_hash)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    w.Plan.shape = shape;
    w.Plan.rows = rows;
    w.Plan.targets = targets;
    w.Plan.pad = pad;
    for (int t = 0; t < ticks; t++) {
        if (jobs) purr_world_tick_on(&w, jobs);
        else purr_world_tick(&w);
    }
    if (world_hash) *world_hash = purr_world_hash(&w);
    const uint64_t d = state_digest(&w, shape);
    purr_world_free(&w);
    return d;
}

PURR_TEST(world_own_edit_costs_pairs_match_and_threads_agree)
{
#ifdef PURR_OWN_EDIT_COSTS_THREADS
    const purr_jobs *pool = purr_platform_jobs();
#endif
    for (int pair = 0; pair < 5; pair++) {
        const int a = pair * 2 + 1;
        const int b = pair * 2 + 2;
        uint64_t ha1 = 0, hb1 = 0;
        const uint64_t da = run_digest(a, 240, 16, 0, 6, NULL, &ha1);
        const uint64_t db = run_digest(b, 240, 16, 0, 6, NULL, &hb1);
        PURR_CHECK(da == db);
#ifdef PURR_OWN_EDIT_COSTS_THREADS
        if (pool && pool->threads >= 2u) {
            uint64_t hap = 0, hbp = 0;
            // Include enough Pad rows on PusherPosReadEdit (shape 10) so the tick engages the pool
            const int pad = pair == 4 ? 20000 : 0;
            uint64_t ha_pad = 0, hb_pad = 0;
            const uint64_t da1 = run_digest(a, 240, 16, pad, 6, NULL, &ha_pad);
            const uint64_t db1 = run_digest(b, 240, 16, pad, 6, NULL, &hb_pad);
            const uint64_t dap = run_digest(a, 240, 16, pad, 6, pool, &hap);
            const uint64_t dbp = run_digest(b, 240, 16, pad, 6, pool, &hbp);
            PURR_CHECK(da1 == db1 && dap == da1 && dbp == db1);
            PURR_CHECK(hap == ha_pad && hbp == hb_pad);
        }
#endif
    }
}

#ifdef PURR_OWN_EDIT_COSTS_THREADS
static int cmp_double(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void measure_one(const int shape, const char *sys_name, const bool use_pool, double *out_least, double *out_med, uint64_t *out_digest)
{
    enum { ROWS = 4000, TARGETS = 48, PAD = 40000, WARM = 10, TICKS = 80 };
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    w.Plan.shape = shape;
    w.Plan.rows = ROWS;
    w.Plan.targets = TARGETS;
    w.Plan.pad = PAD;

    purr_profile prof = {0};
    purr_jobs jobs = {0};
    if (use_pool) {
        const purr_jobs *plat = purr_platform_jobs();
        if (plat) jobs = *plat;
    } else {
        jobs.threads = 1u;
    }
    jobs.profile = &prof;

    double times[TICKS];
    int n = 0;
    for (int t = 0; t < WARM + TICKS; t++) {
        purr_profile_clear(&prof);
        purr_world_tick_on(&w, &jobs);
        if (t >= WARM) {
            for (uint32_t i = 0; i < prof.systems.count; i++) {
                if (strcmp(prof.systems.items[i].name, sys_name) == 0) {
                    times[n++] = prof.systems.items[i].ms * 1000.0;
                    break;
                }
            }
        }
    }
    *out_digest = state_digest(&w, shape);
    qsort(times, (size_t)n, sizeof(double), cmp_double);
    *out_least = n > 0 ? times[0] : -1.0;
    *out_med = n > 0 ? times[n / 2] : -1.0;
    purr_profile_free(&prof);
    purr_world_free(&w);
}

PURR_TEST(world_own_edit_costs_time)
{
    if (!getenv("PURR_OWN_EDIT_COSTS_TIME")) return;
    enum { ROUNDS = 9 };
    static const struct {
        const char *name;
        int shape_a, shape_b;
        const char *sys_a, *sys_b;
    } pairs[] = {
        {"tower_light", 1, 2, "TowerLightMut", "TowerLightEdit"},
        {"tower_arena", 3, 4, "TowerArenaMut", "TowerArenaEdit"},
        {"pusher_light", 5, 6, "PusherLightMut", "PusherLightEdit"},
        {"pusher_ownread", 7, 8, "PusherOwnReadMut", "PusherOwnReadEdit"},
        {"pusher_posread", 9, 10, "PusherPosReadMut", "PusherPosReadEdit"},
    };
    const purr_jobs *pool = purr_platform_jobs();
    const uint32_t pool_threads = pool ? pool->threads : 1u;
    for (size_t p = 0; p < sizeof(pairs) / sizeof(pairs[0]); p++) {
        for (int mode = 0; mode < 2; mode++) {
            const bool use_pool = mode == 1;
            double a_med[ROUNDS], b_med[ROUNDS], a_least[ROUNDS], b_least[ROUNDS], r_med[ROUNDS], r_least[ROUNDS];
            uint64_t da = 0, db = 0;
            for (int r = 0; r < ROUNDS; r++) {
                if (r % 2 == 0) {
                    measure_one(pairs[p].shape_a, pairs[p].sys_a, use_pool, &a_least[r], &a_med[r], &da);
                    measure_one(pairs[p].shape_b, pairs[p].sys_b, use_pool, &b_least[r], &b_med[r], &db);
                } else {
                    measure_one(pairs[p].shape_b, pairs[p].sys_b, use_pool, &b_least[r], &b_med[r], &db);
                    measure_one(pairs[p].shape_a, pairs[p].sys_a, use_pool, &a_least[r], &a_med[r], &da);
                }
                PURR_CHECK(da == db);
                r_med[r] = b_med[r] / a_med[r];
                r_least[r] = b_least[r] / a_least[r];
            }
            qsort(a_med, ROUNDS, sizeof(double), cmp_double);
            qsort(b_med, ROUNDS, sizeof(double), cmp_double);
            qsort(a_least, ROUNDS, sizeof(double), cmp_double);
            qsort(b_least, ROUNDS, sizeof(double), cmp_double);
            qsort(r_med, ROUNDS, sizeof(double), cmp_double);
            qsort(r_least, ROUNDS, sizeof(double), cmp_double);
            printf("    %-15s %2uT | mut: med=%7.1f us least=%7.1f us | edit: med=%7.1f us least=%7.1f us | edit/mut med=%.3f [%.3f..%.3f] least=%.3f [%.3f..%.3f]\n",
                   pairs[p].name, use_pool ? pool_threads : 1u, a_med[4], a_least[4], b_med[4], b_least[4], r_med[4], r_med[2], r_med[6],
                   r_least[4], r_least[2], r_least[6]);
        }
    }
}
#endif
