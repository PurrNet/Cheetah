#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/predict_rows.h"
#include "purr_test.h"

typedef struct ref_hier_entry {
    int64_t purr_order;
    purr_entity key;
    purr_hierarchy_node value;
} ref_hier_entry;

_Static_assert(sizeof(ref_hier_entry) == 88, "ref_hier_entry layout must match purr_map0_entry");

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

// Reference parent lookup straight from the world's hierarchy map entries (independent of generated code).
static purr_entity ref_parent_of(const purr_world *w, const purr_entity e, const purr_entity *parents, const uint32_t cap)
{
    if (purr_entity_is_null(e)) return (purr_entity){0};
    const uint32_t slot = purr_entity_slot_index_key(&w->entities, e.birth, e.lineage);
    return slot < cap ? parents[slot] : (purr_entity){0};
}

static purr_entity *build_parent_table(const purr_world *w, uint32_t *out_cap)
{
    const uint32_t cap = purr_entity_slots_used(&w->entities);
    purr_entity *parents = calloc(cap ? cap : 1u, sizeof *parents);
    if (!parents) return NULL;
    const int32_t n = purr_list_read_count(&w->heap, w->purr_hierarchy.nodes.entries);
    for (int32_t i = 0; i < n; i++) {
        const ref_hier_entry *en = purr_list_read(&w->heap, w->purr_hierarchy.nodes.entries, i, sizeof *en);
        if (!en || en->purr_order <= 0 || purr_entity_is_null(en->value.parent)) continue;
        const uint32_t slot = purr_entity_slot_index_key(&w->entities, en->key.birth, en->key.lineage);
        if (slot < cap) parents[slot] = en->value.parent;
    }
    *out_cap = cap;
    return parents;
}

#ifndef OWNED
static bool ref_where(const purr_world *w, purr_entity e, const purr_entity *parents, const uint32_t cap, double p[3])
{
    for (uint32_t depth = 0u; depth < 4096u; depth++) {
        const purr_entity up = ref_parent_of(w, e, parents, cap);
        if (purr_entity_is_null(up)) break;
        e = up;
    }
    if (!purr_has_Transform(w, e)) return false;
    const Transform t = purr_get_Transform(w, e);
    p[0] = (double)t.localPosition.x;
    p[1] = (double)t.localPosition.y;
    p[2] = (double)t.localPosition.z;
    return true;
}
#else
static bool ref_owned(const purr_world *w, purr_entity e, const purr_player_id player, const purr_entity *parents, const uint32_t cap)
{
    for (uint32_t depth = 0u; depth < 4096u; depth++) {
        if (purr_has_Owner(w, e)) return purr_player_equal(purr_get_Owner(w, e).player, player);
        e = ref_parent_of(w, e, parents, cap);
        if (purr_entity_is_null(e)) break;
    }
    return false;
}
#endif

static bool entity_has_any_tracked_comp(const purr_world *w, const purr_entity e)
{
    return purr_has_Hero(w, e) || purr_has_Root(w, e) || purr_has_Part(w, e) || purr_has_Item(w, e) || purr_has_Badge(w, e);
}

// Reference purr_predict_row decision for every live entity in a hierarchy world,
// holding Pass 1 (_skip lane loops) and Pass 2 (child list walk) to exact parity.
static void verify_world_parity(purr_world *w, const purr_player_id player, const purr_world *ahead_from)
{
    uint32_t cap = 0u;
    purr_entity *parents = build_parent_table(w, &cap);
    PURR_REQUIRE(parents != NULL);
    uint8_t *prev_far = calloc(cap ? cap : 1u, 1u);
    PURR_REQUIRE(prev_far != NULL);
    for (uint32_t i = 0u; i < cap; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_is_null(e)) prev_far[i] = purr_has_purr_far(w, e) ? 1u : 0u;
    }

    purr_player_set near = {0};
#ifndef OWNED
    const bool any = ahead_from
        ? purr_game_api.predict_ahead(w, ahead_from, player, &near)
        : purr_game_api.predict_far(w, player, &near);
    const uint64_t since = ahead_from ? ahead_from->purr_identity_clock : 0u;
    const uint64_t clock = w->purr_identity_clock;

    double lo[3] = {0.0, 0.0, 0.0}, hi[3] = {0.0, 0.0, 0.0};
    uint32_t owned = 0u;
    for (uint32_t i = 0u; i < cap; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_is_null(e) || !purr_has_Owner(w, e)) continue;
        if (!purr_player_equal(purr_get_Owner(w, e).player, player)) continue;
        double p[3];
        if (!ref_where(w, e, parents, cap, p)) continue;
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
#else
    (void)ahead_from;
    const bool any = purr_game_api.predict_far(w, player, &near);
#endif

    purr_player_set want_near = {0};
    bool want_any = false;
    for (uint32_t i = 0u; i < cap; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_is_null(e) || !entity_has_any_tracked_comp(w, e)) continue;

        bool want_far = false;
#ifdef OWNED
        want_far = !ref_owned(w, e, player, parents, cap);
#else
        double p[3];
        // In RANGE, only archetypes that store a position (Transform) have a purr_far column.
        if (owned && purr_has_Transform(w, e) && ref_where(w, e, parents, cap, p)) {
            const bool keep_born = since && e.birth >= since && e.birth + 1u < clock && !prev_far[i];
            if (!keep_born) {
                for (uint32_t k = 0u; k < 3u; k++) want_far |= !(p[k] >= lo[k] && p[k] <= hi[k]);
            }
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
    free(prev_far);
    free(parents);
}

static void run_op(purr_world *w, const Op op)
{
    w->Op = op;
    purr_world_tick(w);
}

// Explicit hierarchy scenarios: far root + near child, near root + far child,
// owned inheritance, child Owner override, 3-level chains, unpositioned children,
// reparenting in a predicted tick, and destroying a parent.
PURR_TEST(predict_hierarchy_scenarios)
{
    static purr_world w, prev;
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w); // EarlySpawned Setup

    const purr_player_id p0 = purr_player_from_index(0);
    const purr_player_id p1 = purr_player_from_index(1);
    const purr_player_id p2 = purr_player_from_index(2);
    const Refs r = w.Refs;

    // 1. Verify initial tagging for all players (including p2 whose Hero is parented to carrier at x=5)
    verify_world_parity(&w, p2, NULL);
    verify_world_parity(&w, p1, NULL);
    verify_world_parity(&w, p0, NULL);

#ifndef OWNED
    // Far root (x=200) with near local child (0,0,0) -> child MUST be far
    PURR_REQUIRE(purr_has_purr_far(&w, r.farRoot));
    PURR_REQUIRE(purr_has_purr_far(&w, r.farChild));
    // Near root (x=4) with far local child (500,0,0) -> child MUST be near
    PURR_REQUIRE(!purr_has_purr_far(&w, r.nearRoot));
    PURR_REQUIRE(!purr_has_purr_far(&w, r.nearChild));
    // Unpositioned badges have no Transform, so in RANGE they are never far
    PURR_REQUIRE(!purr_has_purr_far(&w, r.nearBadge));
    PURR_REQUIRE(!purr_has_purr_far(&w, r.farBadge));
    PURR_REQUIRE(!purr_has_purr_far(&w, r.heroBadge));
    // 3-level chain under hero0 (x=0) is near despite large local positions
    PURR_REQUIRE(!purr_has_purr_far(&w, r.chainMid));
    PURR_REQUIRE(!purr_has_purr_far(&w, r.chainLeaf));
    // Relic starts unparented at x=200 -> far
    PURR_REQUIRE(purr_has_purr_far(&w, r.relic));
#else
    // OWNED: children under hero0 inherit Player 0 ownership through 1 and 2 hops
    PURR_REQUIRE(!purr_has_purr_far(&w, r.ownedChild));
    PURR_REQUIRE(!purr_has_purr_far(&w, r.chainMid));
    PURR_REQUIRE(!purr_has_purr_far(&w, r.chainLeaf));
    // Child's own Owner (Player 1) overrides parent hero0's Owner (Player 0)
    PURR_REQUIRE(purr_has_purr_far(&w, r.overrideChild));
    // Unpositioned badge under hero0 inherits ownership; under unowned roots stays far
    PURR_REQUIRE(!purr_has_purr_far(&w, r.heroBadge));
    PURR_REQUIRE(purr_has_purr_far(&w, r.nearBadge));
    PURR_REQUIRE(purr_has_purr_far(&w, r.farBadge));
    // Relic is unowned -> far; farChild/nearChild under unowned roots -> far
    PURR_REQUIRE(purr_has_purr_far(&w, r.relic));
    PURR_REQUIRE(purr_has_purr_far(&w, r.farChild));
    PURR_REQUIRE(purr_has_purr_far(&w, r.nearChild));
#endif

    // 2. Verify far children do NOT tick in predicted ticks, while near children DO
    const int far_spins0 = purr_get_Part(&w, r.farChild).spins;
    const int leaf_spins0 = purr_get_Part(&w, r.chainLeaf).spins;
    const int relic_ticks0 = purr_get_Item(&w, r.relic).ticks;
    purr_world_copy(&prev, &w);
    purr_world_tick(&w);
    purr_player_set near = {0};
    purr_game_api.predict_born(&w, &prev, p0, &near);
    PURR_REQUIRE(purr_get_Part(&w, r.farChild).spins == far_spins0);
    PURR_REQUIRE(purr_get_Part(&w, r.chainLeaf).spins == leaf_spins0 + 1);
    PURR_REQUIRE(purr_get_Item(&w, r.relic).ticks == relic_ticks0);
    purr_world_free(&prev);

    // 3. Reparent relic onto hero0 DURING a predicted tick:
    //    In OWNED, predict_born detects the hierarchy list change and returns false so session re-tags with predict_far.
    purr_world_copy(&prev, &w);
    run_op(&w, (Op){.kind = 1, .child = r.relic, .parent = r.hero0});
    memset(&near, 0, sizeof near);
    const bool kept_pickup = purr_game_api.predict_born(&w, &prev, p0, &near);
    purr_world_free(&prev);
#ifdef OWNED
    PURR_REQUIRE(!kept_pickup);
#else
    (void)kept_pickup;
#endif
    purr_game_api.predict_far(&w, p0, &near);
    PURR_REQUIRE(!purr_has_purr_far(&w, r.relic));

    const int relic_ticks1 = purr_get_Item(&w, r.relic).ticks;
    purr_world_copy(&prev, &w);
    purr_world_tick(&w);
    PURR_REQUIRE(purr_game_api.predict_born(&w, &prev, p0, &near));
    purr_world_free(&prev);
    PURR_REQUIRE(purr_get_Item(&w, r.relic).ticks == relic_ticks1 + 1);

    // 4. Drop relic (unparent) DURING a predicted tick: stops being predicted on the next tick.
    purr_world_copy(&prev, &w);
    run_op(&w, (Op){.kind = 2, .child = r.relic});
    memset(&near, 0, sizeof near);
    const bool kept_drop = purr_game_api.predict_born(&w, &prev, p0, &near);
    purr_world_free(&prev);
#ifdef OWNED
    PURR_REQUIRE(!kept_drop);
#else
    (void)kept_drop;
#endif
    purr_game_api.predict_far(&w, p0, &near);
    PURR_REQUIRE(purr_has_purr_far(&w, r.relic));

    const int relic_ticks2 = purr_get_Item(&w, r.relic).ticks;
    purr_world_copy(&prev, &w);
    purr_world_tick(&w);
    PURR_REQUIRE(purr_game_api.predict_born(&w, &prev, p0, &near));
    purr_world_free(&prev);
    PURR_REQUIRE(purr_get_Item(&w, r.relic).ticks == relic_ticks2);

    // 5. Destroy a parent (nearRoot, which has nearChild and nearBadge) and re-check parity
    w.purr_predicting = false;
    run_op(&w, (Op){.kind = 3, .child = r.nearRoot});
    PURR_REQUIRE(!purr_entity_alive(&w.entities, r.nearRoot));
    PURR_REQUIRE(!purr_entity_alive(&w.entities, r.nearChild));
    PURR_REQUIRE(!purr_entity_alive(&w.entities, r.nearBadge));
    verify_world_parity(&w, p0, NULL);
    verify_world_parity(&w, p1, NULL);

    // 6. Check near_same on a world where a parented entity (and bareOwned) changed / stayed same
    purr_world_copy(&prev, &w);
    verify_world_parity(&w, p0, NULL);
    purr_player_set same_near = {0};
    purr_game_api.predict_far(&w, p0, &same_near);
    PURR_REQUIRE(purr_game_api.near_same(&w, &prev, &same_near, p0));
    // Reparenting farChild under hero1 changes purr_hierarchy.nodes (confirmed vs predicted)
    run_op(&prev, (Op){.kind = 1, .child = r.farChild, .parent = r.hero1});
    PURR_REQUIRE(!purr_game_api.near_same(&w, &prev, &same_near, p0));
    purr_world_free(&prev);

    purr_world_free(&w);
}

// Random worlds with >4096 unparented rows, pure-child archetypes, mixed archetypes,
// multi-level chains, holes, sparse Owner, reparenting, destroys, and predict_ahead.
PURR_TEST(predict_hierarchy_parity_random)
{
    static purr_world w;
#ifndef OWNED
    static purr_world q;
#endif
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w); // EarlySpawned Setup

    uint64_t seed = 0x517CC1B727220A95ull;
    const uint32_t used0 = purr_entity_slots_used(&w.entities);

    for (int round = 0; round < 4; round++) {
        // Mutate positions, owners, and mark some rows dead on round 1 to create chunk holes
        const uint32_t used = purr_entity_slots_used(&w.entities);
        for (uint32_t i = 0u; i < used; i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (purr_entity_is_null(e)) continue;
            if (purr_entity_equal(e, w.Refs.hero0) || purr_entity_equal(e, w.Refs.hero1)) continue;
            const bool kill = (round == 1) && ((rng_next(&seed) & 15u) == 0u);
            if (purr_has_Transform(&w, e)) {
                Transform t = purr_get_Transform(&w, e);
                const bool owned = purr_has_Owner(&w, e);
                t.localPosition = owned
                    ? (purr_float3){(float)((int32_t)(rng_next(&seed) % 81u) - 40),
                                    (float)((int32_t)(rng_next(&seed) % 81u) - 40),
                                    (float)((int32_t)(rng_next(&seed) % 81u) - 40)}
                    : (purr_float3){rng_coord(&seed, -65.0, 65.0),
                                    rng_coord(&seed, -65.0, 65.0),
                                    rng_coord(&seed, -65.0, 65.0)};
                purr_set_Transform(&w, e, t);
            }
            if (purr_has_Owner(&w, e)) {
                const uint32_t p = (uint32_t)(rng_next(&seed) % 5u);
                purr_set_Owner(&w, e, (Owner){.player = purr_player_from_index((int32_t)p)});
            }
            if (kill) {
                if (purr_has_Root(&w, e)) { Root v = purr_get_Root(&w, e); v.dead = true; purr_set_Root(&w, e, v); }
                else if (purr_has_Part(&w, e)) { Part v = purr_get_Part(&w, e); v.dead = true; purr_set_Part(&w, e, v); }
                else if (purr_has_Item(&w, e)) { Item v = purr_get_Item(&w, e); v.dead = true; purr_set_Item(&w, e, v); }
                else if (purr_has_Badge(&w, e)) { Badge v = purr_get_Badge(&w, e); v.dead = true; purr_set_Badge(&w, e, v); }
            }
        }
        w.purr_predicting = false;
        if (round == 1) purr_world_tick(&w); // Destroys marked rows and their descendants

        // Apply a batch of random reparents, unparents, owner toggles, and parented spawns
        for (int k = 0; k < 24; k++) {
            const uint32_t slot_c = (uint32_t)(rng_next(&seed) % used0);
            const uint32_t slot_p = (uint32_t)(rng_next(&seed) % used0);
            const purr_entity child = purr_entity_in_slot(&w.entities, slot_c);
            const purr_entity parent = purr_entity_in_slot(&w.entities, slot_p);
            if (purr_entity_is_null(child) || purr_entity_equal(child, w.Refs.hero0)) continue;
            const uint32_t act = (uint32_t)(rng_next(&seed) % 4u);
            if (act == 0u && !purr_entity_is_null(parent) && !purr_entity_equal(child, parent)) {
                run_op(&w, (Op){.kind = 1, .child = child, .parent = parent});
            } else if (act == 1u) {
                run_op(&w, (Op){.kind = 2, .child = child});
            } else if (act == 2u && purr_has_Item(&w, child)) {
                const int32_t own = (int32_t)(rng_next(&seed) % 5u) - 1;
                run_op(&w, (Op){.kind = 4, .child = child, .owner = own});
            } else if (act == 3u && !purr_entity_is_null(parent)) {
                run_op(&w, (Op){.kind = 6, .child = w.Refs.hero0, .parent = parent, .x = 200.0f});
            }
        }

        // Verify parity for players 0..5 (player 5 owns nothing) twice in a row (unchanged-page skip)
        for (int p = 0; p < 6; p++) {
            verify_world_parity(&w, purr_player_from_index(p), NULL);
            verify_world_parity(&w, purr_player_from_index(p), NULL);
        }

#ifndef OWNED
        // Verify predict_ahead parity (box->since != 0) with parented recent births
        if (round == 2) {
            purr_world_copy(&q, &w);
            q.purr_identity_clock = w.purr_identity_clock > 2u ? w.purr_identity_clock - 2u : 1u;
            w.purr_predicting = false;
            purr_world_tick(&w);
            purr_world_tick(&w);
            for (int p = 0; p < 4; p++) {
                verify_world_parity(&w, purr_player_from_index(p), &q);
            }
            purr_world_free(&q);
        }
#endif
    }
    purr_world_free(&w);
}
