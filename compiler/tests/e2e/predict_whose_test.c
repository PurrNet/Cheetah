#include "game.h"
#include "purr_test.h"

// The first player goes to and fro, as they always would; the second presses something else every tick, so every guess at
// them is wrong. What the first one's machine predicts of what's near is held against the match itself, tick by tick.

#define TICKS 1024u

typedef struct shown {
    bool any;
    purr_float2 own, near;
} shown;

static void to_and_fro(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = (Controls){.move = purr_f2((tick / 20u) & 1u ? 0.02f : -0.02f, 0.0f)};
}

static void restless(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = (Controls){.move = purr_f2(0.0f, (float)(tick * 7u % 13u) * 0.001f)};
}

static bool look(const void *world, const int32_t player, shown *out)
{
    const purr_world *w = world;
    bool own = false, near = false;
    for (uint32_t row = 0; w && row < w->arch1_Owner_Body.count; row++) {
        if (purr_player_index(PURR_AT(w, arch1_Owner_Body, Owner, row).player) != player) continue;
        out->own = PURR_AT(w, arch1_Owner_Body, Body, row).position;
        own = true;
    }
    for (uint32_t row = 0; w && row < w->arch0_Body_Walker.count; row++) {
        out->near = PURR_AT(w, arch0_Body_Walker, Body, row).position;
        near = true;
    }
    return own && near;
}

typedef struct played {
    uint32_t confirmed, again, kept; // Over the counted part of the match
    uint32_t compared, own_off, near_off;
} played;

static played play(const float apart, const float latency)
{
    static shown match[TICKS], guess[TICKS];
    memset(match, 0, sizeof match);
    memset(guess, 0, sizeof guess);
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(37);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = latency});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, now);
    ((purr_world *)(uintptr_t)purr_server_world(server))->Field.apart = apart;
    purr_client *clients[2] = {0};
    purr_client_status from = {0};
    for (uint32_t frame = 0; frame < 600u; frame++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        for (uint32_t k = 0; k < 2u; k++) {
            if (!clients[k] && frame == k * 60u) { // One after the other, so that the first is the first player
                const purr_client_desc cd = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + k),
                                             .server = purr_loopback_address(1), .sample = k ? restless : to_and_fro, .lead = 2};
                clients[k] = purr_client_create(&cd, now);
            }
            if (clients[k]) purr_client_update(clients[k], now);
        }
        const purr_client_status is = purr_client_status_of(clients[0]);
        const purr_world *sure = purr_client_verified_world(clients[0]);
        if (is.state != PURR_SESSION_CONNECTED || !sure) continue;
        if (is.verified_tick < TICKS) match[is.verified_tick].any = look(sure, 0, &match[is.verified_tick]);
        if (frame == 240u) from = is; // Both are in, and the clocks have settled
        if (frame <= 240u || is.predicted_tick >= TICKS || is.predicted_tick <= is.verified_tick) continue;
        guess[is.predicted_tick].any = look(purr_client_world(clients[0]), 0, &guess[is.predicted_tick]);
    }
    const purr_client_status is = purr_client_status_of(clients[0]);
    PURR_CHECK(is.state == PURR_SESSION_CONNECTED && is.resyncs == 0 && is.world_resends == 0);
    played out = {.confirmed = is.verified_tick - from.verified_tick, .again = is.again_ticks - from.again_ticks,
                  .kept = is.near_kept - from.near_kept};
    for (uint32_t t = 0; t < TICKS; t++) {
        if (!match[t].any || !guess[t].any) continue;
        out.compared++;
        out.own_off += memcmp(&match[t].own, &guess[t].own, sizeof match[t].own) != 0;
        out.near_off += memcmp(&match[t].near, &guess[t].near, sizeof match[t].near) != 0;
    }
    PURR_CHECK(out.confirmed > 300u && out.compared > 250u);
    for (uint32_t k = 0; k < 2u; k++) purr_client_destroy(clients[k]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return out;
}

// About a tick in ten runs again, for what's far to be no older than a quarter of a second, where each confirmed tick
// had every predicted one after it run again
PURR_TEST(what_a_player_far_away_presses_runs_nothing_near_again)
{
    static const float latencies[] = {0.04f, 0.1f}; // The second is past how long a guess holds a key (guess_seconds)
    for (uint32_t i = 0; i < 2u; i++) {
        const played far = play(1000.0f, latencies[i]);
        PURR_CHECK(far.kept * 10u > far.confirmed * 8u);
        PURR_CHECK(far.again < far.confirmed);
        PURR_CHECK(far.own_off == 0u); // ...and what's near is what the match comes to
#if !defined OWNED
        PURR_CHECK(far.near_off == 0u);
#endif
    }
}

PURR_TEST(what_a_player_nearby_presses_counts)
{
    const played near = play(2.0f, 0.04f);
    PURR_CHECK(near.own_off == 0u);
#if defined OWNED
    PURR_CHECK(near.kept * 10u > near.confirmed * 8u); // Nothing of theirs is predicted, however near it is
#else
    PURR_CHECK(near.kept * 10u < near.confirmed);
    PURR_CHECK(near.again > near.confirmed * 3u);
#endif
}
