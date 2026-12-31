#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

extern bool purr_test_same_live_fast(const purr_world *p, const purr_world *q, const purr_player_set *near,
                                     purr_player_id player, bool commanded);
extern bool purr_test_same_live_slow(const purr_world *p, const purr_world *q, const purr_player_set *near,
                                     purr_player_id player, bool commanded);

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
    const uint32_t kind = rng_u32(rng, 9u);
    if (kind <= 1u) {
        run_op(w, (Op){
            .kind = 1,
            .x = rng_u32(rng, 2u) ? (float)(int32_t)(rng_u32(rng, 30u) - 15u) : 100.0f + (float)rng_u32(rng, 80u),
            .hp = (int32_t)rng_u32(rng, 100u),
            .owner = rng_u32(rng, 4u) == 0u ? (int32_t)rng_u32(rng, 3u) : -1,
            .count = 1 + (int32_t)rng_u32(rng, 5u),
            .withTag = rng_u32(rng, 3u) == 0u,
            .withNotes = rng_u32(rng, 4u) == 0u,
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
            if (rng_u32(&rng, 4u) == 0u) unpack_roundtrip(&q, rng_u32(&rng, 2u) ? &base : NULL);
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
