#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/predict_rows.h"
#include "purr_test.h"

extern bool purr_test_same_live_fast(const purr_world *p, const purr_world *q, const purr_player_set *near,
                                     purr_player_id player, bool commanded);
extern bool purr_test_same_live_slow(const purr_world *p, const purr_world *q, const purr_player_set *near,
                                     purr_player_id player, bool commanded);
extern void purr_test_local_correct_slow(purr_local *l, const purr_view_correction *c);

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

static purr_entity pick_alive(const purr_world *w, uint64_t *s, bool skip_first_two, bool want_far, const purr_world *far_ref)
{
    const uint32_t used = purr_entity_slots_used(&w->entities);
    if (used == 0u) return (purr_entity){0};
    const uint32_t start = rng_u32(s, used);
    for (uint32_t k = 0u; k < used; k++) {
        const uint32_t idx = (start + k) % used;
        if (skip_first_two && idx < 2u) continue;
        const purr_entity e = purr_entity_in_slot(&w->entities, idx);
        if (purr_entity_is_null(e)) continue;
        if (far_ref && purr_has_purr_far(far_ref, e) != want_far) continue;
        return e;
    }
    return (purr_entity){0};
}

static void run_op(purr_world *w, Op op)
{
    w->Op = op;
    purr_world_tick(w);
}

static void unpack_roundtrip(purr_world *w, const purr_world *delta_base)
{
    if (delta_base) {
        uint32_t sz = 0u;
        uint8_t *buf = purr_game_api.pack_delta(w, delta_base, NULL, 0u, false, &sz);
        PURR_REQUIRE(buf && sz);
        purr_world next = {0};
        PURR_REQUIRE(purr_game_api.unpack_delta(&next, delta_base, buf, sz));
        purr_world_free(w);
        *w = next;
        free(buf);
    } else {
        const uint32_t sz = purr_world_pack(w, NULL, 0u);
        uint8_t *buf = malloc(sz ? sz : 1u);
        PURR_REQUIRE(buf && purr_world_pack(w, buf, sz) == sz);
        purr_world next = {0};
        PURR_REQUIRE(purr_world_unpack(&next, buf, sz));
        purr_world_free(w);
        *w = next;
        free(buf);
    }
}

static void random_step(purr_world *w, uint64_t *rng, bool allow_away, bool allow_unplaced)
{
    const uint32_t kind = rng_u32(rng, 12u);
    if (kind <= 1u) {
        const purr_entity ref = pick_alive(w, rng, false, false, NULL);
        run_op(w, (Op){
            .kind = 1,
            .target = ref,
            .x = rng_u32(rng, 2u) ? (float)(int32_t)(rng_u32(rng, 30u) - 15u) : 100.0f + (float)rng_u32(rng, 80u),
            .hp = (int32_t)rng_u32(rng, 100u),
            .owner = rng_u32(rng, 4u) == 0u ? (int32_t)rng_u32(rng, 3u) : -1,
            .count = 1 + (int32_t)rng_u32(rng, 5u),
            .withTag = rng_u32(rng, 3u) == 0u,
            .withNotes = rng_u32(rng, 4u) == 0u,
            .withPadded = rng_u32(rng, 3u) == 0u,
            .withLink = rng_u32(rng, 3u) == 0u,
            .killSameTick = rng_u32(rng, 3u) == 0u,
        });
    } else if (kind == 2u) {
        const purr_entity t = pick_alive(w, rng, true, false, NULL);
        run_op(w, (Op){.kind = 2, .target = t});
    } else if (kind == 3u) {
        const purr_entity t = pick_alive(w, rng, false, false, NULL);
        run_op(w, (Op){.kind = 3, .target = t, .x = rng_u32(rng, 2u) ? 4.0f : 140.0f, .hp = 7});
    } else if (kind == 4u) {
        const purr_entity t = pick_alive(w, rng, true, false, NULL);
        run_op(w, (Op){.kind = 4, .target = t, .hp = (int32_t)rng_u32(rng, 9u)});
    } else if (kind == 5u) {
        const purr_entity t = pick_alive(w, rng, true, false, NULL);
        const int32_t own = (int32_t)rng_u32(rng, 4u) - 1;
        run_op(w, (Op){.kind = 5, .target = t, .owner = own});
    } else if (kind == 6u) {
        const purr_entity t = pick_alive(w, rng, true, false, NULL);
        run_op(w, (Op){.kind = 6, .target = t, .hp = (int32_t)rng_u32(rng, 50u)});
    } else if (kind == 7u) {
        const purr_entity t = pick_alive(w, rng, true, false, NULL);
        run_op(w, (Op){.kind = 7, .target = t, .x = (float)(int32_t)(rng_u32(rng, 20u) - 10u), .hp = (int32_t)rng_u32(rng, 50u)});
    } else if (kind == 8u) {
        const purr_entity t = pick_alive(w, rng, true, false, NULL);
        run_op(w, (Op){.kind = 8, .target = t, .hp = (int32_t)rng_u32(rng, 50u)});
    } else if (kind == 9u) {
        const purr_entity t = pick_alive(w, rng, true, false, NULL);
        run_op(w, (Op){.kind = 9, .target = t, .x = rng_u32(rng, 2u) ? 5.0f : 150.0f});
    } else if (kind == 10u) {
        const purr_entity t = pick_alive(w, rng, true, false, NULL);
        if (!purr_entity_is_null(t)) purr_entity_snap(&w->entities, t);
        purr_world_tick(w);
    } else {
        if (allow_away) {
            const purr_entity t = pick_alive(w, rng, true, false, NULL);
            if (!purr_entity_is_null(t)) purr_entity_forget(&w->entities, t, true);
        }
        purr_world_tick(w);
    }
    if (allow_unplaced && rng_u32(rng, 6u) == 0u) {
        const purr_entity key = {w->purr_identity_clock, rng_next(rng) | 1u};
        (void)purr_entity_create_key(&w->entities, key);
    }
}

PURR_TEST(same_live_random_parity)
{
    uint64_t rng = UINT64_C(0x51a7e117e2026123);
    const purr_player_id me = purr_player_from_index(0);
    uint32_t count_true = 0u, count_false = 0u;

    for (uint32_t trial = 0u; trial < 240u; trial++) {
        purr_world base = {0}, p = {0}, q = {0};
        purr_world_init(&base, 1.0f / 60.0f);

        // Include multi-page trials (> 1024 slots) so shared entity pages are exercised alongside dirty pages
        const bool big = (trial % 30u == 0u);
        if (big) {
            run_op(&base, (Op){.kind = 1, .x = 120.0f, .hp = 1, .owner = -1, .count = 1100});
            run_op(&base, (Op){.kind = 1, .x = 2.0f, .hp = 1, .owner = -1, .count = 20});
        } else {
            const int32_t far_n = 8 + (int32_t)rng_u32(&rng, 25u);
            const int32_t near_n = 2 + (int32_t)rng_u32(&rng, 8u);
            run_op(&base, (Op){.kind = 1, .x = 100.0f, .hp = 1, .owner = -1, .count = far_n,
                               .withTag = rng_u32(&rng, 3u) == 0u, .withNotes = rng_u32(&rng, 4u) == 0u});
            run_op(&base, (Op){.kind = 1, .x = -5.0f, .hp = 1, .owner = rng_u32(&rng, 3u) == 0u ? 1 : -1,
                               .count = near_n, .withNotes = rng_u32(&rng, 3u) == 0u});
        }

        purr_world_copy(&p, &base);
        purr_world_copy(&q, &base);
        purr_player_set near = {0};
        purr_game_api.predict_far(&p, me, &near);

        const uint32_t mode = trial % 10u;
        if (mode == 0u) {
            // Far-only spawn in q (same-tick birth+death too): should match!
            purr_world_tick(&p);
            purr_game_api.predict_born(&p, &base, me, &near);
            run_op(&q, (Op){.kind = 1, .x = 150.0f, .hp = 10, .owner = -1, .count = 3, .killSameTick = true});
        } else if (mode == 1u) {
            // Slot divergence: q destroys a far entity before both spawn the same near/far wave
            const purr_entity far_e = pick_alive(&q, &rng, true, true, &p);
            purr_world_tick(&p);
            purr_game_api.predict_born(&p, &base, me, &near);
            run_op(&q, (Op){.kind = 2, .target = far_e});
            const Op wave = {.kind = 1, .x = rng_u32(&rng, 2u) ? 4.0f : 160.0f, .hp = 5, .owner = -1, .count = 4};
            run_op(&p, wave);
            purr_game_api.predict_born(&p, &base, me, &near);
            run_op(&q, wave);
        } else if (mode == 2u) {
            // Clashing same-slot birth: far in p, near in q (must return false)
            run_op(&p, (Op){.kind = 1, .x = 160.0f, .hp = 5, .owner = -1, .count = 1});
            purr_game_api.predict_born(&p, &base, me, &near);
            run_op(&q, (Op){.kind = 1, .x = 2.0f, .hp = 5, .owner = 0, .count = 1});
        } else if (mode == 3u) {
            // Snapshot or delta repair unpacked into q between ticks
            purr_world_tick(&p);
            purr_game_api.predict_born(&p, &base, me, &near);
            if (rng_u32(&rng, 2u)) {
                run_op(&q, (Op){.kind = 1, .x = 150.0f, .hp = 1, .owner = -1, .count = 2});
            } else {
                random_step(&q, &rng, false, false);
            }
            unpack_roundtrip(&q, rng_u32(&rng, 2u) ? &base : NULL);
        } else if (mode == 4u) {
            // Far archetype change + far destroy + far move in q while p ticks normally
            const purr_entity f1 = pick_alive(&q, &rng, true, true, &p);
            purr_world_tick(&p);
            purr_game_api.predict_born(&p, &base, me, &near);
            run_op(&q, (Op){.kind = 4, .target = f1, .hp = 3});
            const purr_entity f2 = pick_alive(&q, &rng, true, true, &p);
            purr_world_tick(&p);
            purr_game_api.predict_born(&p, &base, me, &near);
            run_op(&q, (Op){.kind = 2, .target = f2});
        } else {
            // General multi-step random divergence on p and q
            const uint32_t steps = 1u + rng_u32(&rng, 3u);
            for (uint32_t st = 0u; st < steps; st++) {
                random_step(&p, &rng, mode == 8u, mode == 9u && st + 1u == steps);
                purr_game_api.predict_born(&p, &base, me, &near);
                random_step(&q, &rng, mode == 8u, false);
            }
            if (mode != 8u && rng_u32(&rng, 4u) == 0u) unpack_roundtrip(&q, rng_u32(&rng, 2u) ? &base : NULL);
        }

        for (int cmd = 0; cmd < 2; cmd++) {
            const purr_player_set *nset = (trial & 1u) ? &near : NULL;
            const bool fast = purr_test_same_live_fast(&p, &q, nset, me, cmd != 0);
            const bool slow = purr_test_same_live_slow(&p, &q, nset, me, cmd != 0);
            PURR_REQUIRE(fast == slow);
            if (fast) count_true++;
            else count_false++;
        }

        purr_world_free(&q);
        purr_world_free(&p);
        purr_world_free(&base);
    }

    PURR_CHECK(count_true > 20u);
    PURR_CHECK(count_false > 20u);
}

#ifndef OWNED
// Units on both sides of where the range's outermost tenth begins and of where it ends: what differs of one there may wait
PURR_TEST(same_live_at_the_edge)
{
    uint64_t rng = UINT64_C(0x3d6e00f5a7b1c924);
    const purr_player_id me = purr_player_from_index(0);
    uint32_t waited = 0u, counted = 0u;
    for (uint32_t trial = 0u; trial < 300u; trial++) {
        purr_world base = {0}, p = {0}, q = {0};
        purr_world_init(&base, 1.0f / 60.0f);
        const bool link = rng_u32(&rng, 3u) == 0u;
        run_op(&base, (Op){.kind = 1, .x = 20.75f, .hp = 1, .owner = rng_u32(&rng, 3u) == 0u ? 1 : -1, .count = trial % 50u ? 12 : 600,
                           .withPadded = rng_u32(&rng, 3u) == 0u, .withLink = link, .withTag = !link && rng_u32(&rng, 2u),
                           .withNotes = !link && rng_u32(&rng, 2u)});
        purr_world_copy(&p, &base);
        purr_world_copy(&q, &base);
        purr_player_set near = {0};
        purr_game_api.predict_far(&p, me, &near);
        const purr_entity e = pick_alive(&p, &rng, true, false, &p);
        static const int kinds[] = {3, 3, 3, 4, 5, 6, 7, 8};
        const int kind = kinds[rng_u32(&rng, 8u)];
        // Where it is but for a little, which may wait, or anywhere
        const float beside = purr_has_Transform(&p, e) && rng_u32(&rng, 2u) ? purr_get_Transform(&p, e).localPosition.x + 0.1f : 0.0f;
        run_op(&p, (Op){0});
        run_op(&q, (Op){.kind = kind, .target = e, .hp = 1 + (int32_t)rng_u32(&rng, 9u), .owner = (int32_t)rng_u32(&rng, 3u) - 1,
                        .x = kind != 3 ? 1.0f : beside > 0.0f ? beside : 20.75f + 0.5f * (float)rng_u32(&rng, 12u)});
        for (int cmd = 0; cmd < 2; cmd++) {
            const purr_player_set *nset = (trial & 1u) ? &near : NULL;
            const bool fast = purr_test_same_live_fast(&p, &q, nset, me, cmd != 0);
            PURR_REQUIRE(fast == purr_test_same_live_slow(&p, &q, nset, me, cmd != 0));
            const bool differs = purr_entity_alive(&q.entities, e) && kind == 3; // Its hp, whatever else
            if (differs && fast) waited++;
            else if (differs) counted++;
        }
        purr_world_free(&q);
        purr_world_free(&p);
        purr_world_free(&base);
    }
    PURR_CHECK(counted > 10u);
    PURR_CHECK(waited > 10u);
}
#endif

PURR_TEST(predict_born_random_parity)
{
    uint64_t rng = UINT64_C(0xdeadbeef1337c0de);
    const purr_player_id me = purr_player_from_index(0);

    for (uint32_t trial = 0u; trial < 80u; trial++) {
        purr_world a = {0}, b = {0}, prev = {0};
        purr_world_init(&a, 1.0f / 60.0f);

        const int32_t init_n = (trial % 20u == 0u) ? 1100 : 25;
        run_op(&a, (Op){.kind = 1, .x = 120.0f, .hp = 1, .owner = -1, .count = init_n});
        run_op(&a, (Op){.kind = 1, .x = 3.0f, .hp = 1, .owner = -1, .count = 5});

        purr_player_set near_a = {0};
        purr_game_api.predict_far(&a, me, &near_a);
        purr_world_copy(&prev, &a);

        // Destroy an old entity so new births reuse its slot, then spawn a wave (with same-tick kills too)
        const purr_entity victim = pick_alive(&a, &rng, true, false, NULL);
        run_op(&a, (Op){.kind = 2, .target = victim});
        run_op(&a, (Op){
            .kind = 1,
            .x = rng_u32(&rng, 2u) ? 2.0f : 140.0f,
            .hp = 10,
            .owner = rng_u32(&rng, 3u) == 0u ? (int32_t)rng_u32(&rng, 3u) : -1,
            .count = 1 + (int32_t)rng_u32(&rng, 20u),
            .withTag = rng_u32(&rng, 2u) != 0u,
            .killSameTick = rng_u32(&rng, 2u) != 0u,
        });
        if (trial % 5u == 0u) unpack_roundtrip(&a, NULL);

        purr_world_copy(&b, &a);
        purr_player_set near_b = near_a;

        (void)purr_game_api.predict_born(&a, &prev, me, &near_a);

        // Reference slow walk on `b` (which has pre-predict_born tags) vs `a` (post-predict_born)
        const uint64_t born = b.purr_identity_clock - 1u;
        const bool tagged_born = born && b.entities.key_clock == born;
#ifndef OWNED
        double lo_x = 0.0, hi_x = 0.0;
        uint32_t owned_n = 0u;
        for (uint32_t i = 0u; i < purr_entity_slots_used(&b.entities); i++) {
            const purr_entity e = purr_entity_in_slot(&b.entities, i);
            if (purr_entity_is_null(e) || !purr_has_Owner(&b, e) || !purr_has_Transform(&b, e)) continue;
            if (!purr_player_equal(purr_get_Owner(&b, e).player, me)) continue;
            const double px = (double)purr_get_Transform(&b, e).localPosition.x;
            if (!owned_n || px < lo_x) lo_x = px;
            if (!owned_n || px > hi_x) hi_x = px;
            owned_n++;
        }
        lo_x -= 25.0;
        hi_x += 25.0;
#endif
        for (uint32_t i = 0u; i < purr_entity_slots_used(&b.entities); i++) {
            const purr_entity_slot *s = purr_entity_slot_of(&b.entities, i);
            if (s->state != PURR_ENTITY_ALIVE) continue;
            if (!tagged_born || s->entity.birth != born) {
                PURR_REQUIRE(purr_has_purr_far(&a, s->entity) == purr_has_purr_far(&b, s->entity));
                continue;
            }
            bool is_far = false;
#ifdef OWNED
            is_far = !purr_has_Owner(&b, s->entity) || !purr_player_equal(purr_get_Owner(&b, s->entity).player, me);
#else
            if (owned_n && purr_has_Transform(&b, s->entity)) {
                const double x = (double)purr_get_Transform(&b, s->entity).localPosition.x;
                is_far = !(x >= lo_x && x <= hi_x);
            }
#endif
            PURR_REQUIRE(purr_has_purr_far(&a, s->entity) == is_far);
            if (!is_far && purr_has_Owner(&b, s->entity)) {
                const int32_t who = purr_player_index(purr_get_Owner(&b, s->entity).player);
                if (who >= 0) purr_players_add(&near_b, (uint32_t)who);
            }
        }
        PURR_REQUIRE(memcmp(&near_a, &near_b, sizeof near_a) == 0);

        purr_world_free(&prev);
        purr_world_free(&b);
        purr_world_free(&a);
    }
}

static void check_corrections_equal(const purr_local *fast, const purr_local *slow)
{
    static const uint32_t sizes[] = {sizeof(purr_entity), sizeof(purr_correction_Transform)};
    static const purr_columns cols = {2, 4, sizes};
    const purr_attached *af = &fast->purr_corrections_Transform;
    const purr_attached *as = &slow->purr_corrections_Transform;
    PURR_REQUIRE(af->rows.count == as->rows.count);
    for (uint32_t r = 0u; r < af->rows.count; r++) {
        const purr_entity e = purr_attached_entity(af, &cols, r);
        const uint32_t sr = purr_attached_find(as, &cols, e);
        PURR_REQUIRE(sr != PURR_ATTACHED_NONE);
        const purr_correction_Transform *cf = purr_attached_get(af, &cols, r);
        const purr_correction_Transform *cs = purr_attached_get(as, &cols, sr);
        PURR_REQUIRE(cf->valid == cs->valid);
        PURR_REQUIRE(cf->snaps == cs->snaps);
        PURR_REQUIRE(memcmp(&cf->error, &cs->error, sizeof cf->error) == 0);
        PURR_REQUIRE(memcmp(cf->gone, cs->gone, sizeof cf->gone) == 0);
    }
}

PURR_TEST(local_correct_random_parity)
{
    uint64_t rng = UINT64_C(0xc044ec7102026abc);
    const purr_player_id me = purr_player_from_index(0);
    uint32_t nonempty_trials = 0u;

    for (uint32_t trial = 0u; trial < 180u; trial++) {
        purr_world base = {0}, bprev = {0}, before = {0}, aprev = {0}, after = {0}, vprev = {0}, verified = {0};
        purr_world_init(&base, 1.0f / 60.0f);

        // Multi-chunk trials exercise all-far chunk skipping alongside dirty chunks
        const bool big = (trial % 25u == 0u);
        if (big) {
            run_op(&base, (Op){.kind = 1, .x = 120.0f, .hp = 1, .owner = -1, .count = 1100});
            run_op(&base, (Op){.kind = 1, .x = 2.0f, .hp = 1, .owner = 0, .count = 20});
        } else {
            run_op(&base, (Op){.kind = 1, .x = 100.0f, .hp = 1, .owner = -1, .count = 10 + (int32_t)rng_u32(&rng, 20u)});
            run_op(&base, (Op){.kind = 1, .x = -5.0f, .hp = 1, .owner = 0, .count = 4 + (int32_t)rng_u32(&rng, 10u)});
            run_op(&base, (Op){.kind = 1, .x = 15.0f, .hp = 1, .owner = 1, .count = 4 + (int32_t)rng_u32(&rng, 8u)});
        }

        // Verified branch (confirmed clock)
        purr_world_copy(&vprev, &base);
        purr_world_tick(&vprev);
        purr_world_copy(&verified, &vprev);
        random_step(&verified, &rng, false, false);

        // Before branch (predicted before correction)
        purr_world_copy(&bprev, &base);
        purr_player_set near = {0};
        purr_game_api.predict_far(&bprev, me, &near);
        purr_world_tick(&bprev);
        purr_game_api.predict_born(&bprev, &base, me, &near);
        purr_world_copy(&before, &bprev);
        random_step(&before, &rng, false, false);
        purr_game_api.predict_born(&before, &bprev, me, &near);

        // After branch (predicted after correction): turn entities far/near, die, born, snap, lose Transform
        purr_world_copy(&aprev, &vprev);
        purr_game_api.predict_far(&aprev, me, &near);
        purr_world_copy(&after, &verified);
        const uint32_t muts = 1u + rng_u32(&rng, 4u);
        for (uint32_t m = 0u; m < muts; m++) {
            const uint32_t act = rng_u32(&rng, 7u);
            const purr_entity t = pick_alive(&after, &rng, true, false, NULL);
            if (act == 0u && !purr_entity_is_null(t)) {
                // Move near -> far or far -> near
                run_op(&after, (Op){.kind = 3, .target = t, .x = rng_u32(&rng, 2u) ? 3.0f : 150.0f, .hp = 1});
            } else if (act == 1u && !purr_entity_is_null(t)) {
                // Change owner (turns far/near under Owned)
                run_op(&after, (Op){.kind = 5, .target = t, .owner = rng_u32(&rng, 2u) ? 0 : 1});
            } else if (act == 2u && !purr_entity_is_null(t)) {
                // Destroy
                run_op(&after, (Op){.kind = 2, .target = t});
            } else if (act == 3u) {
                // Birth
                run_op(&after, (Op){.kind = 1, .x = rng_u32(&rng, 2u) ? 2.0f : 140.0f, .hp = 5, .owner = rng_u32(&rng, 2u) ? 0 : -1, .count = 2});
            } else if (act == 4u && !purr_entity_is_null(t)) {
                // Snap in after (or before/verified)
                if (rng_u32(&rng, 3u) == 0u) purr_entity_snap(&before.entities, t);
                else purr_entity_snap(&after.entities, t);
            } else if (act == 5u && !purr_entity_is_null(t)) {
                // Lose / regain Transform
                run_op(&after, (Op){.kind = 9, .target = t, .x = 6.0f});
            } else {
                random_step(&after, &rng, false, false);
            }
        }
        purr_game_api.predict_far(&after, me, &near);

        purr_local lfast = {0}, lslow = {0};
        purr_local_init(&lfast);
        purr_local_init(&lslow);

        // Two rounds so pre-existing corrections (accumulate, snap-reset, remove) are also verified
        for (int round = 0; round < 2; round++) {
            const bool use_prev = (trial + (uint32_t)round) & 1u;
            const purr_view_correction vc = {
                .before = round == 0 ? &before : &after,
                .before_previous = use_prev ? (round == 0 ? &bprev : &aprev) : NULL,
                .after = round == 0 ? &after : &before,
                .after_previous = use_prev ? (round == 0 ? &aprev : &bprev) : NULL,
                .alpha = use_prev ? 0.35f : 1.0f,
                .verified = &verified,
                .verified_previous = use_prev ? &vprev : NULL,
                .verified_alpha = use_prev ? 0.6f : 1.0f,
            };
            purr_local_correct(&lfast, &vc);
            purr_test_local_correct_slow(&lslow, &vc);
            check_corrections_equal(&lfast, &lslow);
            if (lfast.purr_corrections_Transform.rows.count > 0u) nonempty_trials++;
        }

        purr_local_free(&lfast);
        purr_local_free(&lslow);
        purr_world_free(&verified);
        purr_world_free(&vprev);
        purr_world_free(&after);
        purr_world_free(&aprev);
        purr_world_free(&before);
        purr_world_free(&bprev);
        purr_world_free(&base);
    }

    PURR_CHECK(nonempty_trials > 40u);
}

PURR_TEST(near_same_list_bytes_cases)
{
    purr_heaps a = {0}, b = {0};
    purr_heaps *const saved_match = purr_world_heaps[PURR_IN_MATCH];
    purr_heaps *const saved_local = purr_world_heaps[PURR_IN_LOCAL];
    purr_text_use(&a, saved_local);

    // Null vs null, and null vs allocated-empty
    purr_list empty_null = {0};
    purr_list empty_alloc = {0};
    *(int32_t *)purr_list_add(&empty_alloc, sizeof(int32_t), PURR_IN_MATCH) = 7;
    purr_list_clear(&empty_alloc, sizeof(int32_t));
    PURR_REQUIRE(purr_near_same_list_bytes(&a, empty_null, &a, empty_null, sizeof(int32_t)));
    PURR_REQUIRE(purr_near_same_list_bytes(&a, empty_null, &a, empty_alloc, sizeof(int32_t)));
    PURR_REQUIRE(purr_near_same_list_bytes(&a, empty_alloc, &a, empty_null, sizeof(int32_t)));

    // Flat lists: shared, equal after COW, different after COW, different length
    purr_list flat_a = {0};
    for (int32_t i = 0; i < 16; i++) *(int32_t *)purr_list_add(&flat_a, sizeof(int32_t), PURR_IN_MATCH) = i;
    purr_heaps_copy(&b, &a);
    purr_list flat_b = flat_a;
    PURR_REQUIRE(purr_near_same_list_bytes(&a, flat_a, &b, flat_b, sizeof(int32_t)));

    purr_text_use(&b, saved_local);
    *(int32_t *)purr_list_at_mut(flat_b, 5, sizeof(int32_t)) = 5;
    PURR_REQUIRE(purr_near_same_list_bytes(&a, flat_a, &b, flat_b, sizeof(int32_t)));

    *(int32_t *)purr_list_at_mut(flat_b, 5, sizeof(int32_t)) = 99;
    PURR_REQUIRE(!purr_near_same_list_bytes(&a, flat_a, &b, flat_b, sizeof(int32_t)));

    *(int32_t *)purr_list_at_mut(flat_b, 5, sizeof(int32_t)) = 5;
    *(int32_t *)purr_list_add(&flat_b, sizeof(int32_t), PURR_IN_MATCH) = 99;
    PURR_REQUIRE(!purr_near_same_list_bytes(&a, flat_a, &b, flat_b, sizeof(int32_t)));

    // Chunked lists (> 2500 ints = multiple 4KB chunks): shared, COW equal, COW diff in middle and tail
    purr_heaps_free(&b);
    purr_text_use(&a, saved_local);
    purr_list big_a = {0};
    for (int32_t i = 0; i < 2500; i++) *(int32_t *)purr_list_add(&big_a, sizeof(int32_t), PURR_IN_MATCH) = i;
    purr_heaps_copy(&b, &a);
    purr_list big_b = big_a;
    PURR_REQUIRE(purr_near_same_list_bytes(&a, big_a, &b, big_b, sizeof(int32_t)));

    purr_text_use(&b, saved_local);
    *(int32_t *)purr_list_at_mut(big_b, 1234, sizeof(int32_t)) = 1234;
    PURR_REQUIRE(purr_near_same_list_bytes(&a, big_a, &b, big_b, sizeof(int32_t)));

    *(int32_t *)purr_list_at_mut(big_b, 1234, sizeof(int32_t)) = -1;
    PURR_REQUIRE(!purr_near_same_list_bytes(&a, big_a, &b, big_b, sizeof(int32_t)));

    *(int32_t *)purr_list_at_mut(big_b, 1234, sizeof(int32_t)) = 1234;
    *(int32_t *)purr_list_at_mut(big_b, 2499, sizeof(int32_t)) = -2;
    PURR_REQUIRE(!purr_near_same_list_bytes(&a, big_a, &b, big_b, sizeof(int32_t)));

    purr_text_use(saved_match, saved_local);
    purr_heaps_free(&b);
    purr_heaps_free(&a);
}

PURR_TEST(near_same_gap_bytes)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_world p = {0}, q = {0};
    purr_world_init(&p, 1.0f / 60.0f);
    run_op(&p, (Op){.kind = 10, .hp = 7, .count = 42});
    purr_world_copy(&q, &p);

    purr_player_set near = {0};
    purr_game_api.predict_far(&p, me, &near);
    PURR_REQUIRE(purr_game_api.near_same(&p, &q, &near, me));

    // Distinct padding bytes inside List<Gap> must still compare equal.
    purr_heaps *const saved_match = purr_world_heaps[PURR_IN_MATCH];
    purr_heaps *const saved_local = purr_world_heaps[PURR_IN_LOCAL];
    purr_text_use(&q.heap, saved_local);
    Gap *elem = (Gap *)purr_list_at_mut(q.GapBox.items, 0, sizeof(Gap));
    PURR_REQUIRE(elem != NULL);
    PURR_REQUIRE(sizeof(Gap) >= 8u);
    memset((uint8_t *)elem + 1, 0xA5, 3u);
    purr_text_use(saved_match, saved_local);
    PURR_REQUIRE(purr_game_api.near_same(&p, &q, &near, me));

    // Mutating a real field inside List<Gap> must compare not equal.
    elem->id = 99;
    PURR_REQUIRE(!purr_game_api.near_same(&p, &q, &near, me));
    elem->id = 42;
    PURR_REQUIRE(purr_game_api.near_same(&p, &q, &near, me));

    // Distinct padding bytes inside a task frame holding Gap must still compare equal.
    PURR_REQUIRE(q.purr_tasks_function_HoldGap.count == 1u);
    typedef struct test_hold_gap_row {
        purr_task task;
        int64_t purr_cause_path;
        int32_t purr_state;
        int32_t purr_until;
        float purr_left;
        Gap g;
        uint8_t purr_pad0[4];
    } test_hold_gap_row;
    const uint32_t tsz = (uint32_t)sizeof(test_hold_gap_row);
    const purr_columns tcols = {1u, 7u, &tsz};
    test_hold_gap_row *row = (test_hold_gap_row *)purr_table_column_mut(&q.purr_tasks_function_HoldGap, &tcols, 0u, 0u);
    PURR_REQUIRE(row != NULL);
    PURR_REQUIRE(row->g.kind == 7u && row->g.id == 42);
    memset(row->g.purr_pad0, 0x5A, sizeof row->g.purr_pad0);
    memset(row->purr_pad0, 0x3C, sizeof row->purr_pad0);
    PURR_REQUIRE(purr_game_api.near_same(&p, &q, &near, me));

    // Mutating a real field inside the task frame's Gap must compare not equal.
    row->g.kind = 8u;
    PURR_REQUIRE(!purr_game_api.near_same(&p, &q, &near, me));
    row->g.kind = 7u;
    PURR_REQUIRE(purr_game_api.near_same(&p, &q, &near, me));

    purr_world_free(&q);
    purr_world_free(&p);
}
