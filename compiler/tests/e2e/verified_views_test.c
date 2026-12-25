#include <string.h>

#include "game.h"
#include "purr_test.h"

// `verified` parameters in views: what views read of the server-confirmed world beside the one
// they draw, on a C host with one world, with two worlds that disagree, and on a client that
// predicts wrong for a while.

static purr_views views;

static bool shield_at(const uint32_t tick)
{
    return (tick >= 89u && tick <= 92u) || (tick >= 149u && tick <= 152u) || (tick >= 239u && tick <= 242u);
}

static purr_entity target(const purr_world *w, const int32_t id)
{
    for (uint32_t i = 0; w && i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Target(w, e) && purr_get_Target(w, e).id == id) return e;
    }
    return (purr_entity){0};
}

static int bits(const int a, const int b, const int c, const int d)
{
    return (a ? 1 << a : 0) | (b ? 1 << b : 0) | (c ? 1 << c : 0) | (d ? 1 << d : 0);
}

// Plays the match on `w` up to `ticks`, the second player raising the shield
// when `shield` says.
static void play(purr_world *w, const uint32_t ticks, const bool shield)
{
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_player_joined(w, purr_player_from_index(0));
    purr_world_player_joined(w, purr_player_from_index(1));
    for (uint32_t tick = 0; tick < ticks; tick++) {
        purr_world_set_input(w, purr_player_from_index(1), (Controls){.shield = shield && shield_at(tick)});
        purr_world_tick(w);
    }
}

// One world and no server: it's the confirmed one too.
PURR_TEST(verified_views_one_world)
{
    static purr_world world;
    static purr_local local;
    play(&world, 260u, true);
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    const Seen *seen = &local.Seen;
    PURR_CHECK(seen->drawn == bits(1, 2, 3, 5) && seen->both == seen->drawn && seen->confirmed == seen->drawn);
    PURR_CHECK(seen->mismatch == 0 && seen->ahead == 0 && seen->confirmedOnly == 0 && seen->scoreAhead == 0);
    PURR_CHECK(seen->plates == 4); // Target 2's armor
    PURR_CHECK(seen->corpses == 1 << 2 && seen->drawnCorpses == 1 << 2 && seen->fresh == bits(1, 3, 5, 0));
    PURR_CHECK(seen->sureMost == 1);
    PURR_CHECK(purr_get_Target_local(&local, target(&world, 3)).sure == 1); // Local fields, through a `verified` parameter
    purr_local_free(&local);
    purr_world_free(&world);
}

// Two worlds that went differently: the one drawn never had the shield. A
// The same causal spawn is one entity in both worlds even when its initializer
// was predicted differently. A spawn omitted from one world still has no join.
PURR_TEST(verified_views_two_worlds)
{
    static purr_world drawn, confirmed;
    static purr_local local;
    play(&drawn, 245u, false);
    play(&confirmed, 245u, true);
    purr_local_init(&local);
    const purr_entity four = target(&drawn, 4), five = target(&confirmed, 5);
    PURR_REQUIRE(!purr_entity_is_null(four) && purr_entity_equal(four, five)); // One spawn, corrected values
    PURR_REQUIRE(purr_entity_is_null(target(&drawn, 3)) && !purr_entity_is_null(target(&confirmed, 3)));
    purr_frame(&drawn, NULL, 1.0f, &confirmed, NULL, 1.0f, &local, &views);
    const Seen *seen = &local.Seen;
    // Drawn: 1 and 2, the target the shield would have kept from coming, and 4
    PURR_CHECK(seen->drawn == bits(1, 2, 4, 6));
    // In both: 4 and 5 are the same causal entity with differing values.
    PURR_CHECK(seen->both == bits(1, 2, 4, 0) && seen->mismatch == 1);
    PURR_CHECK(seen->ahead == 1); // Target 1 took a hit only the drawn world had
    PURR_CHECK(seen->plates == 4);
    // The confirmed world's own entities, whatever the drawn one has
    PURR_CHECK(seen->confirmed == bits(1, 2, 3, 5) && seen->confirmedOnly == 1);
    PURR_CHECK(purr_get_Target_local(&local, target(&confirmed, 3)).sure == 1);
    // Target 1 is Dead as drawn, and isn't as confirmed
    PURR_CHECK(seen->drawnCorpses == bits(1, 2, 0, 0) && seen->corpses == 1 << 2 && seen->fresh == bits(1, 4, 0, 0));
    PURR_CHECK(seen->scoreAhead == 1 && seen->sureMost == 1 && drawn.Score.points == 11);
    purr_local_free(&local);
    purr_world_free(&drawn);
    purr_world_free(&confirmed);
}

// ---------------------------------------------------------------------------
// A client that predicts

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[2];
static int who[2] = {0, 1};
static double now;
static purr_local local;
static uint32_t unconfirmed_frames; // Frames target 6, which the server never had, was drawn

static void sample(void *user, const uint32_t tick, void *input)
{
    *(Controls *)input = (Controls){.shield = *(const int *)user == 1 && shield_at(tick)};
}

static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) purr_client_update(clients[i], now);
        purr_server_update(server, now);
        const purr_view_worlds view = purr_client_view(clients[0]);
        if (!purr_entity_is_null(target(view.current, 6))) unconfirmed_frames++;
        purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &local, &views);
        // What's confirmed is never what only a prediction had
        PURR_CHECK(local.Seen.sureMost <= 1 && (local.Seen.confirmed & bits(4, 6, 0, 0)) == 0);
        PURR_CHECK((local.Seen.corpses & (1 << 1)) == 0 && local.Seen.mismatch == 0);
    }
}

PURR_TEST(verified_views_through_wrong_predictions)
{
    now = 0.0;
    net = purr_loopback_create(2024);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    purr_local_init(&local);
    unconfirmed_frames = 0;
    for (int i = 0; i < 2; i++) {
        const purr_client_desc client = {
            .game = &purr_game_api,
            .transport = purr_loopback_endpoint(net, (uint32_t)i + 2u),
            .server = purr_loopback_address(1),
            .sample = sample,
            .user = &who[i],
            .lead = 2,
        };
        clients[i] = purr_client_create(&client, now);
    }
    const Seen *seen = &local.Seen;

    // Past tick 100. At 90 the first player's machine predicted a hit and ten
    // points the server never gave, and at 91 a destroy it never made: its
    // views saw the drawn world ahead of the confirmed one for a while, and
    // the confirmed world's view kept running for the target meanwhile
    run(2.2);
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 105 && match->Time.tick < 145);
    PURR_CHECK(purr_client_status_of(clients[0]).again_ticks > 0);
    PURR_CHECK(seen->ahead > 0 && seen->scoreAhead > 0 && seen->confirmedOnly > 0);
    PURR_CHECK(seen->sureMost == 1 && match->Score.points == 1);
    PURR_CHECK(seen->both == bits(1, 2, 3, 0) && seen->confirmed == bits(1, 2, 3, 0));
    const purr_entity three = target(match, 3);
    // Its view of the confirmed world drew target 3 every frame, through the wrong destroy
    const int sure_three = purr_get_Target_local(&local, three).sure;
    PURR_CHECK(sure_three > 0 && sure_three == purr_get_Target_local(&local, target(match, 1)).sure);

    // Past tick 151: a target it predicted, which never was, was drawn and
    // never taken from both worlds; and target 1 was Dead as drawn only
    run(3.2);
    match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 160 && match->Time.tick < 200);
    PURR_CHECK(unconfirmed_frames > 0 && (seen->drawn & (1 << 6)) != 0);
    PURR_CHECK((seen->both & (1 << 6)) == 0 && (seen->fresh & (1 << 6)) == 0);
    PURR_CHECK(seen->drawnCorpses == 1 << 1 && seen->corpses == 0);
    PURR_CHECK(seen->fresh == bits(1, 2, 3, 0));

    // Past tick 241: target 2 is Dead for good, and the target the server
    // spawned is the one both worlds have, not the one predicted on its handle
    run(4.6);
    match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 250 && !purr_entity_is_null(target(match, 5)));
    PURR_CHECK(seen->corpses == 1 << 2 && seen->drawnCorpses == bits(1, 2, 0, 0));
    PURR_CHECK((seen->drawn & bits(4, 5, 0, 0)) == bits(4, 5, 0, 0));
    PURR_CHECK(seen->both == bits(1, 2, 3, 5) && seen->confirmed == bits(1, 2, 3, 5) && seen->mismatch == 0);
    PURR_CHECK(seen->plates == 4);
    for (int i = 0; i < 2; i++) {
        PURR_CHECK(purr_client_status_of(clients[i]).state == PURR_SESSION_CONNECTED);
        PURR_CHECK(purr_client_status_of(clients[i]).resyncs == 0 && purr_client_status_of(clients[i]).world_resends == 0);
    }
    for (int i = 0; i < 2; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_local_free(&local);
}
