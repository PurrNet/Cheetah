#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// handler_lanes_net.purr on a server and two clients a tenth of a second away, over a network that loses and
// delays datagrams. Each client predicts both players' strikes, guessing the other's, and runs its ticks again
// when a guess was wrong or late, beside the worlds of its last ticks. Its handlers put back only the lanes they
// changed: were one to lose a write or keep a page it shouldn't, a tick's hash wouldn't be the server's and the
// server would send the world again (resyncs), and what's left at the end wouldn't be the server's.

enum { POSTS = 40 };

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[2];
static double now;
static uint32_t stop_at; // The tick the players let go at

// A strike every few ticks at a post that goes by the tick, another rhythm for each player, so a guess by a
// player's last input is wrong most of the times it matters
static void sample(void *user, const uint32_t tick, void *input)
{
    const uint32_t who = (uint32_t)(size_t)user;
    Controls *c = input;
    *c = (Controls){0};
    if (tick >= stop_at) return;
    c->move = purr_f2(who ? -1.0f : 1.0f, 0.0f);
    if (tick % (who ? 5u : 3u) == 0) c->strike = 1 + (int32_t)((tick * (who ? 7u : 11u)) % 97u);
}

static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) purr_client_update(clients[i], now);
        purr_server_update(server, now);
    }
}

// Whether two worlds have the same posts and bodies, field by field
static bool same(const purr_world *a, const purr_world *b)
{
    if (!a || !b || a->arch0_Post.count != POSTS || b->arch0_Post.count != POSTS) return false;
    if (a->arch1_Owner_Body.count != 2 || b->arch1_Owner_Body.count != 2) return false;
    for (uint32_t row = 0; row < POSTS; row++) {
        const Post x = PURR_AT(a, arch0_Post, Post, row), y = PURR_AT(b, arch0_Post, Post, row);
        if (memcmp(&x, &y, sizeof x) != 0) return false;
    }
    for (uint32_t row = 0; row < 2; row++) {
        const Body x = PURR_AT(a, arch1_Owner_Body, Body, row), y = PURR_AT(b, arch1_Owner_Body, Body, row);
        if (memcmp(&x, &y, sizeof x) != 0) return false;
    }
    return true;
}

PURR_TEST(handler_lanes_predicted_and_run_again_stay_the_servers)
{
    now = 0.0;
    stop_at = 600;
    net = purr_loopback_create(77);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.1, .jitter = 0.02, .loss = 0.03});
    const purr_server_desc host = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&host, now);
    for (uint32_t i = 0; i < 2; i++) {
        const purr_client_desc desc = {
            .game = &purr_game_api,
            .transport = purr_loopback_endpoint(net, 2 + i),
            .server = purr_loopback_address(1),
            .sample = sample,
            .user = (void *)(size_t)i,
            .lead = 2,
        };
        clients[i] = purr_client_create(&desc, now);
    }
    run(9.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(status.again_ticks > 300u); // It guessed wrong, and ran ticks again
        PURR_CHECK(status.ahead_ticks > status.verified_tick); // ...having run ahead all along
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
    }
    // Everyone let go at tick 600: run on until every machine has confirmed the ticks past it
    run(14.0);
    const purr_world *world = purr_server_world(server);
    PURR_REQUIRE(world && (uint32_t)world->Time.tick > stop_at + 60u);
    int struck = 0, twice = 0, strikes = 0, felt = 0;
    for (uint32_t row = 0; row < world->arch0_Post.count; row++) {
        const Post post = PURR_AT(world, arch0_Post, Post, row);
        struck += post.struck;
        twice += post.twice;
        PURR_CHECK(post.still == post.id * 7 && (post.struck == 0) == (post.by == 0));
    }
    for (uint32_t row = 0; row < world->arch1_Owner_Body.count; row++) {
        const Body body = PURR_AT(world, arch1_Owner_Body, Body, row);
        strikes += body.strikes;
        felt += body.felt;
        PURR_CHECK(body.quiet == 3);
    }
    // Every strike reached its post and its player (300 were sampled; a late input is a strike not made)
    PURR_CHECK(struck > 200 && struck <= 320 && struck == strikes && felt == strikes && twice > 20 && twice < struck);
    for (int i = 0; i < 2; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        PURR_CHECK(same(purr_client_verified_world(clients[i]), world));
        PURR_CHECK(same(purr_client_world(clients[i]), world)); // What it shows: nothing left to guess
    }
    for (int i = 0; i < 2; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
