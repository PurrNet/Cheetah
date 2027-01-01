#include "game.h"
#include "purr/shard_client.h"
#include "purr/shards.h"
#include "purr_test.h"
#include <string.h>

typedef struct seat {
    purr_loopback *net;
    uint32_t first; // Its endpoints, a shard each
} seat;

static void transports(void *user, uint32_t shard, purr_transport out[2])
{
    out[0] = purr_loopback_endpoint(user, 1u + shard);
}

static bool reach(void *user, uint32_t shard, uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)match;
    const seat *s = user;
    *transport = purr_loopback_endpoint(s->net, s->first + shard);
    *server = purr_loopback_address(1u + shard);
    return true;
}

// Turns for 20 ticks, then stands for 20 with its speed still said, as the server takes an input that's late
static void turning(void *user, const uint32_t tick, void *input)
{
    (void)user;
    const uint32_t at = tick % 40u;
    *(Controls *)input = (Controls){.yaw = (float)(tick / 40u * 20u + (at < 20u ? at : 20u)), .speed = 1.0f};
}

// A tick that said something of the border is kept by its hash where the other's turn was guessed right. The guess goes on
// turning in the ticks after, so one where they stood has to run again: taken as predicted, it isn't the server's world
PURR_TEST(a_guess_past_a_kept_tick_is_checked)
{
    purr_loopback *net = purr_loopback_create(42);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04});
    purr_shards *server = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60,
        .world = {{-40, -40, 0}, {40, 40, 0}}, .split = {2, 1, 1}, .transports = transports, .user = net}, 0);
    seat seats[2] = {{net, 100}, {net, 200}};
    purr_shard_client *players[2];
    for (int i = 0; i < 2; i++) {
        players[i] = purr_shard_client_create(&(purr_shard_client_desc){.client = {.game = &purr_game_api,
            .transport = purr_loopback_endpoint(net, seats[i].first), .server = purr_loopback_address(1), .lead = 2,
            .sample = i ? turning : NULL}, .reach = reach, .user = &seats[i]}, 0);
    }
    for (int i = 1; i <= 900; i++) {
        const double now = (double)i / 60.0;
        purr_loopback_set_time(net, now);
        purr_shards_update(server, now);
        for (int k = 0; k < 2; k++) purr_shard_client_update(players[k], now);
    }
    for (int i = 0; i < 2; i++) {
        const purr_client_status s = purr_client_status_of(purr_shard_client_home(players[i]));
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED && s.near_kept > 20);
        PURR_CHECK(s.resyncs == 0);
        purr_shard_client_destroy(players[i]);
    }
    purr_shards_destroy(server);
    purr_loopback_destroy(net);
}
