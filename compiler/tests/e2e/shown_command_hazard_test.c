#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// shown_command_hazard.purr on two machines of a match on a loopback network, in made-up time: each machine plays
// the shown line once, as it predicted the tick, and its listener sends the command; the match runs it for each.

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[2];
static int who[2] = {0, 1};
static purr_local locals[2];
static purr_event_log logs[2];
static purr_views views[2];
static double now;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    (void)input;
}

static void join(const int number)
{
    logs[number].taken = true;
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[number],
        .lead = 2,
        .events = &logs[number],
    };
    clients[number] = purr_client_create(&desc, now);
    purr_local_init(&locals[number]);
}

static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) purr_client_update(clients[i], now);
        purr_server_update(server, now);
        for (int i = 0; i < 2; i++) {
            const purr_client_status status = purr_client_status_of(clients[i]);
            purr_local_set_session(&locals[i], status.state, status.player, 0, false, false, "");
            const purr_view_worlds view = purr_client_view(clients[i]);
            purr_local_events(&locals[i], &logs[i]);
            purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &locals[i], &views[i]);
            // What the machine's code asked of the match goes to the server, as the host's run does (run.h)
            uint32_t size = 0;
            for (const uint8_t *bytes; (bytes = purr_local_command(&locals[i], 0, &size)) != NULL;) {
                PURR_CHECK(purr_client_send_command(clients[i], bytes, size));
                purr_local_command_sent(&locals[i], 0);
            }
        }
    }
}

PURR_TEST(shown_command_hazard_each_machine_sends_it)
{
    now = 0.0;
    net = purr_loopback_create(2026);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    join(0);
    join(1);
    run(2.0);
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 60);
    // Each machine heard the line once...
    PURR_CHECK(locals[0].Played_.heard == 1 && locals[1].Played_.heard == 1);
    // ...and the match ran the command once for each
    printf("runs %d senders %d\n", (int)match->Over.runs, (int)match->Over.senders);
    PURR_CHECK(match->Over.runs == 2 && match->Over.senders == 3);
    for (int i = 0; i < 2; i++) {
        purr_client_destroy(clients[i]);
        purr_event_log_free(&logs[i]);
        purr_local_free(&locals[i]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
