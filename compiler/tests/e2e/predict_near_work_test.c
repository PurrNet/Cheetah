#include <string.h>

#include "game.h"
#include "purr/platform.h"
#include "purr/session.h"
#include "purr_test.h"

static void sample(void *user, const uint32_t tick, void *input)
{
    const float way = (tick / 20u) & 1u ? 1.0f : -1.0f;
    *(Controls *)input = (Controls){.move = user ? purr_f2(0.0f, 0.0f) : purr_f2(way, 0.0f)};
}

PURR_TEST(predict_near_work_touches_only_near_rows_and_pages)
{
    purr_world base = {0};
    purr_world_init(&base, 1.0f / 60.0f);
    const purr_player_id player = purr_player_from_index(0);
    purr_world_player_joined(&base, player);
    purr_world_tick(&base);

    // Expect 4096 units across 4 chunks of 1024 rows each.
    PURR_REQUIRE(base.arch0_Body_Unit.count == 4096u);
    PURR_REQUIRE(base.arch0_Body_Unit.chunks == 4u);

    purr_world pred = {0};
    purr_world_copy(&pred, &base);
    purr_player_set near = {0};
    PURR_REQUIRE(purr_game_api.predict_far(&pred, player, &near));
    // Run one predicted tick so rows cache is populated on `pred`.
    purr_world_tick(&pred);

    // Step 3 more predicted ticks, snapshotting before each tick so all pages are shared (refs >= 2).
    for (int step = 0; step < 3; step++) {
        purr_world snap = {0};
        purr_world_copy(&snap, &pred);
        // Sharing rows cache across world copy keeps the same cache pointer while tags don't change.
        PURR_CHECK(snap.purr_rows_cache != NULL && snap.purr_rows_cache == pred.purr_rows_cache);

        purr_world_tick(&pred);
        // Step 0 settles the cache after the near ephemerals were destroyed (COW clone);
        // once steady, subsequent predicted ticks keep the shared rows cache untouched.
        if (step == 0) PURR_CHECK(pred.purr_rows_cache != NULL && pred.purr_rows_cache != snap.purr_rows_cache);
        else PURR_CHECK(pred.purr_rows_cache == snap.purr_rows_cache);

        // Count row executions: only the 8 near units may advance.
        uint32_t near_ran = 0u, far_ran = 0u;
        const purr_table *const ut = &pred.arch0_Body_Unit;
        const purr_table *const st = &snap.arch0_Body_Unit;
        for (uint32_t row = 0u; row < ut->count; row++) {
            const Body cur = PURR_AT(&pred, arch0_Body_Unit, Body, row);
            const Body was = PURR_AT(&snap, arch0_Body_Unit, Body, row);
            const Unit u = PURR_AT(&pred, arch0_Body_Unit, Unit, row);
            const int delta = cur.ran - was.ran;
            if (u.id < 8) {
                PURR_CHECK(delta == 1);
                near_ran++;
            } else {
                PURR_CHECK(delta == 0);
                if (delta != 0) far_ran++;
            }
        }
        PURR_CHECK(near_ran == 8u);
        PURR_CHECK(far_ran == 0u);

        // All-far chunks (1..3) must not allocate or copy a single column page.
        const uint32_t cols = purr_columns_arch0_Body_Unit.count;
        for (uint32_t chunk = 1u; chunk < ut->chunks; chunk++) {
            for (uint32_t col = 0u; col < cols; col++) {
                PURR_CHECK(ut->pages[(size_t)chunk * cols + col] == st->pages[(size_t)chunk * cols + col]);
            }
        }

        // Mixed chunk 0: only the 2 modified lanes (Body.position.y and Body.ran) may copy;
        // every other lane (entity, scene, Unit.id, purr_far, position.x, position.z, extra) stays shared.
        uint32_t copied_cols = 0u;
        for (uint32_t col = 0u; col < cols; col++) {
            if (ut->pages[col] != st->pages[col]) copied_cols++;
        }
        PURR_CHECK(copied_cols == 2u);

        purr_world_free(&snap);
    }

    // Near ephemerals destroyed themselves (creating holes or shrinking), while all 18 far ephemerals stayed untouched.
    const purr_table *const et = &pred.arch1_Body_Ephemeral;
    uint32_t live_far_eph = 0u;
    for (uint32_t row = 0u; row < et->count; row++) {
        const purr_entity *const ent = purr_table_column(et, &purr_columns_arch1_Body_Ephemeral, row >> purr_columns_arch1_Body_Ephemeral.shift, 0u);
        if (purr_row_gone(&ent[row & ((1u << purr_columns_arch1_Body_Ephemeral.shift) - 1u)])) continue;
        const Body b = PURR_AT(&pred, arch1_Body_Ephemeral, Body, row);
        const Ephemeral e = PURR_AT(&pred, arch1_Body_Ephemeral, Ephemeral, row);
        PURR_CHECK(b.position.x > 100.0f);
        PURR_CHECK(e.left == 99); // Only the initial confirmed tick ran on far ephemerals.
        live_far_eph++;
    }
    PURR_CHECK(live_far_eph == 18u);

    // Mixed far/non-far sys_arch_table (Count): positioned Counters skip far rows (only 4 near advance),
    // while unpositioned Counters (no purr_far column, reading purr_zero_bytes) always advance all 12 rows.
    // Total ticks on `pred`: 1 confirmed + 4 predicted = 5 ticks.
    uint32_t pos_near_ok = 0u, pos_far_ok = 0u, unpos_ok = 0u;
    for (uint32_t row = 0u; row < pred.arch2_Body_Counter.count; row++) {
        const Counter c = PURR_AT(&pred, arch2_Body_Counter, Counter, row);
        if (c.id < 4) {
            PURR_CHECK(c.ticks == 5);
            pos_near_ok++;
        } else {
            PURR_CHECK(c.ticks == 1);
            pos_far_ok++;
        }
    }
    for (uint32_t row = 0u; row < pred.arch3_Counter.count; row++) {
        const Counter c = PURR_AT(&pred, arch3_Counter, Counter, row);
        PURR_CHECK(c.ticks == 5);
        unpos_ok++;
    }
    PURR_CHECK(pos_near_ok == 4u && pos_far_ok == 12u && unpos_ok == 12u);

    purr_world_free(&pred);
    purr_world_free(&base);
}

typedef struct session_hashes {
    uint64_t match, sure, guess;
    uint32_t near_kept;
} session_hashes;

static void run_session(const purr_jobs *jobs, session_hashes *out)
{
    memset(out, 0, sizeof *out);
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(41);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04});
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    PURR_REQUIRE(server != NULL);
    purr_client *clients[2] = {0};
    for (int f = -120; f < 120; f++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        for (uint32_t i = 0u; i < 2u; i++) {
            if (clients[i] || f < -120 + (int)i * 20) continue;
            clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + i),
                .server = purr_loopback_address(1), .sample = sample, .user = i ? server : NULL, .lead = 2,
                .jobs = i ? NULL : jobs}, now);
            PURR_REQUIRE(clients[i] != NULL);
        }
        if (clients[1]) purr_client_update(clients[1], now);
        purr_client_update(clients[0], now);
        if (f < 0) continue;
        out->guess = out->guess * 0x9e3779b97f4a7c15u + purr_world_hash(purr_client_world(clients[0]));
        out->sure = out->sure * 0x9e3779b97f4a7c15u + purr_world_hash(purr_client_verified_world(clients[0]));
    }
    const purr_client_status st = purr_client_status_of(clients[0]);
    PURR_CHECK(st.state == PURR_SESSION_CONNECTED && st.resyncs == 0u && st.predicted_tick > st.verified_tick);
    out->match = purr_world_hash(purr_server_world(server));
    out->near_kept = st.near_kept;
    for (uint32_t i = 0u; i < 2u; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(predict_near_work_matches_across_threads)
{
    session_hashes serial, threaded;
    run_session(NULL, &serial);
    run_session(purr_platform_jobs(), &threaded);
    PURR_CHECK(serial.near_kept > 50u);
    PURR_CHECK(serial.match == threaded.match);
    PURR_CHECK(serial.sure == threaded.sure);
    PURR_CHECK(serial.guess == threaded.guess);
    PURR_CHECK(serial.near_kept == threaded.near_kept);
}
