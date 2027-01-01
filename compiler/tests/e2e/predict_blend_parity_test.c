#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static uint64_t rng_next(uint64_t *s)
{
    uint64_t x = *s;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return *s = x;
}

static float neg_zero(void)
{
    const uint32_t bits = 0x80000000u;
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

static void ref_step(Transform *tr, Mover *m, Tag1 *t, const float dt)
{
    const purr_float3 way = purr_sub_f3(m->goal, tr->localPosition);
    const float far = purr_length_f3(way);
    if (far < 0.5f) {
        m->goal = purr_neg_f3(m->goal);
        t->b = !t->b;
        return;
    }
    tr->localPosition = purr_add_f3(tr->localPosition, purr_mul_f3(purr_div_f3(way, purr_f3_splat(far)), purr_f3_splat(m->speed * dt)));
    m->steps = purr_add_i(m->steps, 1);
    m->out_only = purr_mul_i(m->steps, 3);
    t->a = (uint8_t)(((int32_t)t->a + 1) & 255);
}

static bool ref_fly(Transform *tr, Bullet *b)
{
    tr->localPosition = purr_add_f3(tr->localPosition, b->way);
    b->left = purr_sub_i(b->left, 1);
    return b->left <= 0;
}

static void run_density_case(const uint32_t near_pct, uint64_t *rng)
{
    purr_world w = {0}, snap = {0};
    purr_world_init(&w, 1.0f / 60.0f);

    const uint32_t max_n = 1200u;
    purr_entity *movers = calloc(max_n, sizeof *movers);
    purr_entity *bullets = calloc(max_n, sizeof *bullets);
    uint32_t m_count = 0u, b_count = 0u;
    for (uint32_t i = 0u; i < purr_entity_slots_used(&w.entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_entity_is_null(e)) continue;
        if (purr_has_Mover(&w, e)) movers[m_count++] = e;
        else if (purr_has_Bullet(&w, e)) bullets[b_count++] = e;
    }
    PURR_REQUIRE(m_count == 1100u);
    PURR_REQUIRE(b_count == 1100u);

    Transform *m_tr = calloc(m_count, sizeof *m_tr);
    Mover *m_val = calloc(m_count, sizeof *m_val);
    Tag1 *m_tag = calloc(m_count, sizeof *m_tag);
    bool *m_near = calloc(m_count, sizeof *m_near);

    Transform *b_tr = calloc(b_count, sizeof *b_tr);
    Bullet *b_val = calloc(b_count, sizeof *b_val);
    bool *b_near = calloc(b_count, sizeof *b_near);
    bool *b_alive = calloc(b_count, sizeof *b_alive);

    for (uint32_t i = 0u; i < m_count; i++) {
        const bool is_near = (rng_next(rng) % 100u) < near_pct;
        const float px = is_near ? (float)((int32_t)(rng_next(rng) % 41u) - 20)
                                 : (float)(40 + (int32_t)(rng_next(rng) % 80u));
        const float py = (i & 3u) == 0u ? neg_zero() : 0.0f;
        const float pz = (i & 7u) == 0u ? neg_zero() : (float)((int32_t)(rng_next(rng) % 21u) - 10);
        const bool close_goal = (i % 5u) == 0u;
        const purr_float3 pos = purr_f3(px, py, pz);
        const purr_float3 goal = close_goal ? purr_f3(px + 0.1f, py, pz) : purr_f3(px + 5.0f, 1.0f, pz - 3.0f);
        m_tr[i] = (Transform){.localPosition = pos, .localRotation = purr_identity_q(), .localScale = purr_f3_splat(1.0f)};
        m_val[i] = (Mover){.goal = goal, .speed = 2.5f, .steps = (int32_t)i, .out_only = -777};
        m_tag[i] = (Tag1){.a = (uint8_t)(i & 255u), .b = (i & 1u) != 0u};
        purr_set_Transform(&w, movers[i], m_tr[i]);
        purr_set_Mover(&w, movers[i], m_val[i]);
        purr_set_Tag1(&w, movers[i], m_tag[i]);
    }
    for (uint32_t i = 0u; i < b_count; i++) {
        const bool is_near = (rng_next(rng) % 100u) < near_pct;
        const float bx = is_near ? (float)((int32_t)(rng_next(rng) % 41u) - 20)
                                 : (float)(50 + (int32_t)(rng_next(rng) % 80u));
        b_tr[i] = (Transform){.localPosition = purr_f3(bx, (i & 1u) ? neg_zero() : 0.0f, 0.0f),
                              .localRotation = purr_identity_q(), .localScale = purr_f3_splat(1.0f)};
        // Put left == 1 on many far bullets so any unintended execution would wrongly destroy them.
        b_val[i] = (Bullet){.way = purr_f3(0.25f, -0.5f, 0.125f), .left = (int32_t)(1u + (i % 3u))};
        b_alive[i] = true;
        purr_set_Transform(&w, bullets[i], b_tr[i]);
        purr_set_Bullet(&w, bullets[i], b_val[i]);
    }

    const purr_player_id me = purr_player_from_index(0u);
    purr_player_set near_set = {0};
    purr_game_api.predict_far(&w, me, &near_set);
    for (uint32_t i = 0u; i < m_count; i++) m_near[i] = !purr_has_purr_far(&w, movers[i]);
    for (uint32_t i = 0u; i < b_count; i++) b_near[i] = !purr_has_purr_far(&w, bullets[i]);

    // Step 0: shared pages (copy into snap first -> purr_apart == true on dense chunks)
    // Step 1: owned pages (free snap first -> purr_apart == false on dense chunks, plus holes from step 0 bullet deaths)
    // Step 2: shared pages again with holes present
    for (int step = 0; step < 3; step++) {
        if (step == 0 || step == 2) purr_world_copy(&snap, &w);
        else purr_world_free(&snap);

        w.purr_predicting = true;
        purr_world_tick(&w);

        for (uint32_t i = 0u; i < m_count; i++) {
            if (m_near[i]) ref_step(&m_tr[i], &m_val[i], &m_tag[i], w.Time.dt);
            const Transform got_tr = purr_get_Transform(&w, movers[i]);
            const Mover got_m = purr_get_Mover(&w, movers[i]);
            const Tag1 got_t = purr_get_Tag1(&w, movers[i]);
            PURR_REQUIRE(memcmp(&got_tr.localPosition, &m_tr[i].localPosition, sizeof got_tr.localPosition) == 0);
            PURR_REQUIRE(memcmp(&got_m, &m_val[i], sizeof got_m) == 0);
            PURR_REQUIRE(memcmp(&got_t, &m_tag[i], sizeof got_t) == 0);
        }
        for (uint32_t i = 0u; i < b_count; i++) {
            if (!b_alive[i]) continue;
            if (b_near[i] && ref_fly(&b_tr[i], &b_val[i])) b_alive[i] = false;
            PURR_REQUIRE(purr_entity_alive(&w.entities, bullets[i]) == b_alive[i]);
            if (b_alive[i]) {
                const Transform got_btr = purr_get_Transform(&w, bullets[i]);
                const Bullet got_b = purr_get_Bullet(&w, bullets[i]);
                PURR_REQUIRE(memcmp(&got_btr.localPosition, &b_tr[i].localPosition, sizeof got_btr.localPosition) == 0);
                PURR_REQUIRE(memcmp(&got_b, &b_val[i], sizeof got_b) == 0);
            }
        }
    }

    purr_world_free(&snap);
    purr_world_free(&w);
    free(movers); free(bullets);
    free(m_tr); free(m_val); free(m_tag); free(m_near);
    free(b_tr); free(b_val); free(b_near); free(b_alive);
}

PURR_TEST(blended_lane_loops_bit_exact_across_densities)
{
    uint64_t rng = 0x51a7f3c912345679ull;
    const uint32_t pcts[] = {0u, 10u, 35u, 60u, 90u, 100u};
    for (size_t i = 0; i < sizeof pcts / sizeof pcts[0]; i++) {
        run_density_case(pcts[i], &rng);
    }
}
