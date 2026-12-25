#include "game.h"
#include "purr_test.h"

// Three players hold the same keys, and two leave with them held: the bodies they leave stand still at once, on the
// server and on the machine that watches, whose hash is the server's each tick. A player who then comes to the place
// with the very same keys held is heard, though they are no different from the last ones the place had.

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[3];
static double now;

static void hold(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){.move = 1, .gear = 5, .fire = true, .yaw = 90.0f, .hold = true, .grip = {.tight = true, .hand = 3}};
}

static void join(const int i, const uint32_t endpoint)
{
    clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, endpoint),
        .server = purr_loopback_address(1), .sample = hold, .lead = 2}, now);
}

static void run(const double seconds)
{
    for (const double until = now + seconds; now < until;) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 3; i++) if (clients[i]) purr_client_update(clients[i], now);
        purr_server_update(server, now);
    }
}

// None of it in a world the player's body isn't in
static Body body_of(const void *world, const int32_t player)
{
    const purr_world *w = world;
    if (!w) return (Body){0};
    const purr_entity e = player == 0 ? w->Seats.first : player == 1 ? w->Seats.second : w->Seats.third;
    return purr_entity_exists(&w->entities, e, w->purr_identity_clock) ? purr_get_Body(w, e) : (Body){0};
}

// Whether the body moved each tick of a second or none of them, seen the same by the player's own verified world
static bool moves(const purr_client *c, const int32_t player)
{
    const Body was = body_of(purr_server_world(server), player);
    run(1.0);
    const Body is = body_of(purr_server_world(server), player);
    PURR_CHECK(is.ticks > was.ticks);
    const bool moved = is.moved != was.moved;
    PURR_CHECK(is.moved - was.moved == (moved ? is.ticks - was.ticks : 0));
    const purr_client_status status = purr_client_status_of(c);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
    const Body seen = body_of(purr_client_verified_world(c), player);
#ifdef HIDDEN
    // Another machine may have made player 2's body itself, as it ran the join: a guess no view of it sees (its group is
    // below 0), gone at the next repair, which was never told what they hold
    if (player == 2 && purr_player_index(status.player) != 2) {
        const purr_world *w = purr_client_verified_world(c);
        PURR_CHECK(seen.ticks == 0 || purr_get_Visibility(w, w->Seats.third).group.id < 0);
        PURR_CHECK(seen.moved == 0 && seen.yaw == 0.0f && seen.shots == 0 && seen.charge == 0);
        return moved;
    }
#endif
    PURR_CHECK(seen.ticks > was.ticks && seen.gears == is.gears);
    PURR_CHECK(is.moved - seen.moved == (moved ? is.ticks - seen.ticks : 0));
    return moved;
}

static void play(const purr_net_conditions conditions)
{
    now = 0.0;
    net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, conditions);
    server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    for (int i = 0; i < 3; i++) {
        join(i, (uint32_t)i + 2u);
        run(1.0);
        PURR_CHECK(purr_player_index(purr_client_status_of(clients[i]).player) == i);
    }
    for (int i = 0; i < 3; i++) PURR_CHECK(moves(clients[0], i));

    const uint32_t repairs = purr_client_status_of(clients[0]).repairs;
    for (int i = 1; i < 3; i++) { // One whose body the first player sees, then one it doesn't (HIDDEN)
        purr_client_destroy(clients[i]);
        clients[i] = NULL;
    }
    // A goodbye is one packet, and a bad network can lose it: the server then hears nothing for a while first
    for (const double most = now + 30.0; now < most && purr_server_player_count(server) > 1u;) run(0.1);
    run(1.0);
    for (int i = 1; i < 3; i++) {
        PURR_CHECK(!moves(clients[0], i));
        const Body b = body_of(purr_server_world(server), i);
        PURR_CHECK(b.gears == 2 && b.yaw == 90.0f); // The defaults, but for the [Absolute] field
        PURR_CHECK(b.releases == 1);                 // The button they held went up, once
        PURR_CHECK(b.shots == 1 && b.charge == 0);   // An [Absolute] button too, so what they charged is let off
        const Controls *left = &((const purr_world *)purr_server_world(server))->inputs[i];
        PURR_CHECK(!left->hold && !left->grip.tight && left->grip.hand == 3);
        const purr_world *seen = purr_client_verified_world(clients[0]);
        PURR_CHECK(seen->inputs[i].move == 0 && seen->inputs[i].gear == 2 && !seen->inputs[i].fire);
#ifdef HIDDEN
        PURR_CHECK(seen->inputs[i].yaw == (i == 2 ? 0.0f : 90.0f)); // Player 2's was never this one's to know
#else
        PURR_CHECK(seen->inputs[i].yaw == 90.0f);
#endif
    }
    PURR_CHECK(purr_client_status_of(clients[0]).repairs == repairs); // Each leave came out here as on the server
    PURR_CHECK(moves(clients[0], 0)); // Who stayed is heard as before

    const int32_t unaimed[3] = {0, body_of(purr_server_world(server), 1).unaimed, body_of(purr_server_world(server), 2).unaimed};
    for (int i = 1; i < 3; i++) {
        join(i, (uint32_t)i + 5u);
        run(1.0);
        const int32_t place = purr_player_index(purr_client_status_of(clients[i]).player);
        PURR_CHECK(place > 0 && moves(clients[0], place) && moves(clients[i], place));
        PURR_CHECK(body_of(purr_server_world(server), place).gears == 5);
        PURR_CHECK(place > 0 && body_of(purr_server_world(server), place).unaimed > unaimed[place]); // Not the last one's aim
    }
    for (int i = 0; i < 3; i++) {
        purr_client_destroy(clients[i]);
        clients[i] = NULL;
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(a_player_who_leaves_lets_go)
{
    play((purr_net_conditions){.latency = 0.03});
}

PURR_TEST(a_player_who_leaves_lets_go_on_a_bad_network)
{
    play((purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05});
}
