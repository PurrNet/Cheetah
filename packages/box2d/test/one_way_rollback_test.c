#include <stdio.h>

#include "oneway_rollback.h"
#include "purr_test.h"

// A one-way platform turned by a player's input under two crates resting on it, one asleep and one that never sleeps
// (packages/box2d/test/one_way_rollback.purr), in a match of a server and two clients over a loopback with latency.
// The other client guesses the platform unturned for the ticks it hasn't the first player's input of, so its crates
// rest on in its predicted world after the turn; when the input comes it runs those ticks again from its confirmed
// world, with the turn, and its crates fall through as the server's did. Every tick each client confirmed is the
// server's: no resync, and the hashes kept of the same tick agree on the three machines.

#define TURN 240u // The first tick of the first player's input that turns the platform
#define HASHES 1024u

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[2];
static uint32_t players[2]; // Each client's player, as the session numbers them (the first is 1: PlayerID(0))
static bool connected[2];
static double now;

// Hashes kept of each machine's world after a tick: the server's, then each client's confirmed one
static uint32_t ticks[3][HASHES];
static uint64_t hashes[3][HASHES];

static void keep(const int machine, const uint32_t tick, const void *world)
{
    if (!tick || !world) return;
    ticks[machine][tick % HASHES] = tick;
    hashes[machine][tick % HASHES] = purr_world_hash(world);
}

static void sample(void *user, const uint32_t tick, void *input)
{
    const int c = (int)(intptr_t)user;
    *(Controls *)input = (Controls){.turn = connected[c] && players[c] == 1u && tick >= TURN};
}

static purr_client *join(const int c, const uint32_t endpoint)
{
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, endpoint),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = (void *)(intptr_t)c,
        .lead = 2,
    };
    return purr_client_create(&desc, now);
}

// A crate's height in a world: -100 while it has none
static float crate(const void *world, const int number)
{
    const purr_world *w = world;
    for (uint32_t i = 0; w && i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Crate(w, e) && purr_get_Crate(w, e).number == number)
            return purr_get_Box2D_Body(w, e).position.y;
    }
    return -100;
}

PURR_TEST(box2d_one_way_turned_by_a_player_is_predicted_and_corrected)
{
    now = 0.0;
    net = purr_loopback_create(29);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.1});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    clients[0] = join(0, 2);
    clients[1] = join(1, 3);
    // Frames of the client that doesn't turn: guessed unturned past the turn (crates still on the platform in its
    // predicted world, its confirmed world before the turn), and shown fallen once corrected
    int guessed = 0, shown_fallen = 0;
    int other = -1;
    bool odd = false;
    while (now < 8.0) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int c = 0; c < 2; c++) purr_client_update(clients[c], now);
        purr_server_update(server, now);
        keep(0, purr_server_tick(server), purr_server_world(server));
        for (int c = 0; c < 2; c++) {
            const purr_client_status status = purr_client_status_of(clients[c]);
            if (status.state != PURR_SESSION_CONNECTED) continue;
            connected[c] = true;
            players[c] = status.player.id;
            if (status.player.id != 1u) other = c;
            keep(1 + c, status.verified_tick, purr_client_verified_world(clients[c]));
            if (c != other) continue;
            const void *shown = purr_client_world(clients[c]);
            if (status.verified_tick < TURN && status.predicted_tick > TURN + 3 && crate(shown, 0) > 3.7f
                && crate(shown, 1) > 3.7f)
                guessed++;
            if (status.verified_tick > TURN + 60 && crate(shown, 0) < 1.0f && crate(shown, 1) < 1.0f) shown_fallen++;
        }
    }
    PURR_CHECK(other >= 0);
    const purr_client_status seen = purr_client_status_of(clients[other]);
    printf("    the other client: %d frames guessed unturned past the turn, %u ticks run again, %d frames fallen\n",
           guessed, seen.again_ticks, shown_fallen);
    PURR_CHECK(guessed > 0);           // It predicted through the turn without it...
    PURR_CHECK(seen.again_ticks > 0);  // ...ran those ticks again with it...
    PURR_CHECK(shown_fallen > 50);     // ...and shows the crates fallen through
    for (int c = 0; c < 2; c++) {
        const purr_client_status status = purr_client_status_of(clients[c]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        PURR_CHECK(status.verified_tick > TURN + 200);
        const void *known = purr_client_verified_world(clients[c]);
        for (int n = 0; n < 2; n++) PURR_CHECK(crate(known, n) > 0.45f && crate(known, n) < 0.55f); // On the floor
    }
    for (int n = 0; n < 2; n++) PURR_CHECK(crate(purr_server_world(server), n) > 0.45f && crate(purr_server_world(server), n) < 0.55f);
    // The same tick's world the same on the three machines, the ticks about the turn among them
    int agree = 0, differ = 0, about_turn = 0;
    for (uint32_t i = 0; i < HASHES; i++) {
        const uint32_t tick = ticks[0][i];
        if (!tick) continue;
        for (int c = 1; c <= 2; c++) {
            if (ticks[c][i] != tick) continue;
            if (hashes[c][i] == hashes[0][i]) agree++;
            else differ++;
            about_turn += tick >= TURN && tick < TURN + 30;
        }
    }
    printf("    %d confirmed ticks the server's, %d not, %d about the turn\n", agree, differ, about_turn);
    PURR_CHECK(differ == 0);
    PURR_CHECK(agree > 300);
    PURR_CHECK(about_turn > 10);
    for (int c = 0; c < 2; c++) purr_client_destroy(clients[c]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
