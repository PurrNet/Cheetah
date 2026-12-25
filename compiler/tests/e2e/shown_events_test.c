#include <string.h>

#include "game.h"
#include "purr_test.h"

// A shown line's event (`[Shown] event`, shown_events.purr) beside one written by hand with the same fields: on a C
// host that ticks a world itself, and on a machine of a match on a loopback network in made-up time, whose
// predictions are wrong around the ticks a shield goes up and down.

static purr_views views;

static bool shield_at(const uint32_t tick)
{
    return (tick >= 89u && tick <= 92u) || (tick >= 149u && tick <= 152u);
}

// What the server's ticks hand line 7 over its eleven ticks: 1.5 for the four with the shield up, 1.25 for the rest
#define LINE7_SUM 14.75f

// A host with one world and no server: each event is heard once by both kinds of handler, the two events alike, and
// the world goes the same with a log as without.
PURR_TEST(shown_events_plain_host)
{
    static purr_world world, quiet;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&quiet, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_world *both[] = {&world, &quiet};
    for (int i = 0; i < 2; i++) {
        purr_world_player_joined(both[i], purr_player_from_index(0));
        purr_world_player_joined(both[i], purr_player_from_index(1));
    }
    for (uint32_t tick = 0; tick < 170u; tick++) {
        for (int i = 0; i < 2; i++) purr_world_set_input(both[i], purr_player_from_index(1), (Controls){.shield = shield_at(tick)});
        purr_world_tick_events(&world, NULL, &events);
        purr_world_tick(&quiet);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&quiet));
        if (tick % 3u != 2u) continue;
        purr_local_events(&local, &events);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    const Heard *heard = &local.Heard;
    PURR_CHECK(heard->line7 == 11 && heard->line7Ticks == 0x7FF && heard->line7Again == 0 && heard->line7Sum == LINE7_SUM);
    PURR_CHECK(heard->plain7 == 11 && heard->plain7Ticks == 0x7FF && heard->plain7Again == 0);
    PURR_CHECK(heard->wrong == 0 && heard->late == 1 && heard->lateTick == 150);
    PURR_CHECK(heard->both == ((1 << 1) | (1 << 2)) && heard->bothAgain == 0 && heard->bothSum == 8.0f && heard->plainBoth == 2);
    PURR_CHECK(heard->twice == 2 && heard->twiceOrder == 12);
    PURR_CHECK(heard->pair == 2 && heard->pairSum == 21.0f);
    PURR_CHECK(heard->played == 11 + 1 + 2 + 2 + 2 && heard->other == 0);
    PURR_CHECK(heard->sure == heard->played && heard->sure7 == 11 && heard->sure7Sum == LINE7_SUM);
    PURR_CHECK(heard->sureWrong == 0 && heard->sureLate == 1 && heard->sureBothSum == 8.0f);
    PURR_CHECK(heard->surePair == 2 && heard->surePairSum == 21.0f);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&quiet);
}

// ---------------------------------------------------------------------------
// A match on a network

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[3];
static int who[3] = {0, 1, 2};
static double now;
static purr_local local;       // The first player's machine's
static purr_event_log heard_0; // ...and what its client hands it of the match
static purr_local late;        // A third machine's, which joins a match that has been running a while
static purr_event_log heard_late;
static purr_views views_late;

static void sample(void *user, const uint32_t tick, void *input)
{
    const int player = *(const int *)user;
    Controls *c = input;
    *c = (Controls){0};
    c->shield = player == 1 && shield_at(tick);
}

static purr_client *join(const int number, purr_event_log *events)
{
    if (events) events->taken = true;
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[number],
        .lead = 2,
        .events = events,
    };
    clients[number] = purr_client_create(&desc, now);
    return clients[number];
}

// Runs everything until `until`, in frames of 11 and 22 milliseconds: after each, the first player's machine hears
// what its client has of the match, then runs its views.
static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 3; i++) {
            if (clients[i]) purr_client_update(clients[i], now);
        }
        purr_server_update(server, now);
        const purr_view_worlds view = purr_client_view(clients[0]);
        purr_local_events(&local, &heard_0);
        purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &local, &views);
        // Nothing is certain before the server said so
        PURR_CHECK(local.Heard.sure7 <= local.Heard.line7 && local.Heard.sureWrong == 0);
        if (!clients[2]) continue;
        const purr_view_worlds joined = purr_client_view(clients[2]);
        purr_local_events(&late, &heard_late);
        purr_frame(joined.current, joined.previous, joined.alpha, joined.verified, joined.verified_previous, joined.verified_alpha, &late, &views_late);
    }
}

// The second player raises a shield the first player's machine hears of a round trip late, so it runs the ticks
// around 89 and 149 again, with other values in what the shown lines are handed.
PURR_TEST(shown_events_net_a_corrected_value_is_not_shown_again)
{
    now = 0.0;
    net = purr_loopback_create(2024);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    memset(clients, 0, sizeof clients);
    purr_local_init(&local);
    heard_0 = (purr_event_log){0};
    join(0, &heard_0);
    join(1, NULL);
    const Heard *heard = &local.Heard;

    // Past tick 96. The shield went up at 89 and down at 93: the machine guessed both wrong for a while, ran those
    // ticks again, and each sent line 7 again with the value it should have had.
    run(2.2);
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 100 && match->Time.tick < 145);
    PURR_CHECK(purr_client_status_of(clients[0]).again_ticks > 0);
    // The shown line's event: once for each tick, whatever it was handed when the tick ran again
    PURR_CHECK(heard->line7 == 11 && heard->line7Ticks == 0x7FF && heard->line7Again == 0);
    // ...with what it was first shown with, which is not what the server's ticks handed it
    PURR_CHECK(heard->line7Sum != LINE7_SUM);
    // The event written by hand is another event with another value: heard again for each tick a correction changed
    PURR_CHECK(heard->plain7Ticks == 0x7FF && heard->plain7Again > 0 && heard->plain7 == 11 + heard->plain7Again);
    // Confirmed handlers hear what the server had, once
    PURR_CHECK(heard->sure7 == 11 && heard->sure7Sum == LINE7_SUM);
    // One the correction removed isn't taken back: line 8 was predicted at 90, and the server never sent it
    PURR_CHECK(heard->wrong == 1 && heard->sureWrong == 0);
    // Two of a line in a tick nobody had wrong: two events, in the order sent
    PURR_CHECK(heard->twice == 2 && heard->twiceOrder == 12);

    // Past tick 152. Line 9 is only in the tick as the server ran it: heard then, late, once. Line 11 was sent
    // either way, for both targets, with another value: each target's is heard once, with what it was first shown
    // with (3, the shield down), and confirmed with the server's (4). Line 12 twice in a tick that ran again with
    // other values: two events still.
    run(3.6);
    match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 170);
    PURR_CHECK(heard->late == 1 && heard->lateTick == 150 && heard->sureLate == 1);
    PURR_CHECK(heard->both == ((1 << 1) | (1 << 2)) && heard->bothAgain == 0);
    PURR_CHECK(heard->bothSum == 6.0f && heard->sureBothSum == 8.0f);
    PURR_CHECK(heard->plainBoth == 4); // The one written by hand: each target's as predicted, and again as corrected
    PURR_CHECK(heard->pair == 2 && heard->pairSum == 41.0f && heard->surePair == 2 && heard->surePairSum == 21.0f);
    PURR_CHECK(heard->line7 == 11 && heard->wrong == 1 && heard->twice == 2 && heard->other == 0);
    PURR_CHECK(heard->played == 11 + 1 + 1 + 2 + 2 + 2);
    PURR_CHECK(heard->sure == 11 + 1 + 2 + 2 + 2); // All but line 8, which the server never had
    for (int i = 0; i < 2; i++) {
        PURR_CHECK(purr_client_status_of(clients[i]).state == PURR_SESSION_CONNECTED);
        PURR_CHECK(purr_client_status_of(clients[i]).resyncs == 0);
    }
    for (int i = 0; i < 2; i++) purr_client_destroy(clients[i]);
    memset(clients, 0, sizeof clients);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_event_log_free(&heard_0);
    purr_local_free(&local);
}

// A machine that joins a match that has been running hears no shown line of the ticks before it joined: what a line
// showed then is not shown to it late (a hit sound of a minute ago). What its entities are when it joins is what a
// line kept true shows, from the fields, with no event. From its first tick on it hears each line once, as any
// machine does.
PURR_TEST(shown_events_net_a_late_joiner_hears_no_old_line)
{
    now = 0.0;
    net = purr_loopback_create(2025);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    memset(clients, 0, sizeof clients);
    purr_local_init(&local);
    purr_local_init(&late);
    heard_0 = (purr_event_log){0};
    heard_late = (purr_event_log){0};
    join(0, &heard_0);
    join(1, NULL);

    // Past ticks 85 to 96 and 120: line 7 eleven times, line 8 as the first machine predicted it, line 10 twice
    run(2.2);
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 122 && match->Time.tick < 140);
    PURR_CHECK(local.Heard.line7 == 11 && local.Heard.twice == 2);
    join(2, &heard_late);

    // Past tick 152: line 9 at 150, line 11 at 151 for both targets, line 12 twice at 152
    run(3.6);
    match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 170);
    PURR_CHECK(purr_client_status_of(clients[2]).state == PURR_SESSION_CONNECTED);
    const Heard *heard = &late.Heard;
    // Nothing of the ticks before it joined, as predicted or as confirmed, shown or written by hand
    PURR_CHECK(heard->line7 == 0 && heard->sure7 == 0 && heard->plain7 == 0 && heard->wrong == 0 && heard->twice == 0);
    // ...and each line since, once: the two targets it was sent as they are by then
    PURR_CHECK(heard->late == 1 && heard->lateTick == 150);
    PURR_CHECK(heard->both == ((1 << 1) | (1 << 2)) && heard->bothAgain == 0 && heard->pair == 2 && heard->other == 0);
    PURR_CHECK(heard->played == 1 + 2 + 2);
    PURR_CHECK(heard->sure == 1 + 2 + 2 && heard->sureLate == 1 && heard->sureBothSum == 8.0f && heard->surePair == 2 && heard->surePairSum == 21.0f);
    // The machine that was there all along heard them all
    PURR_CHECK(local.Heard.played == 11 + 1 + 1 + 2 + 2 + 2);
    for (int i = 0; i < 3; i++) purr_client_destroy(clients[i]);
    memset(clients, 0, sizeof clients);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_event_log_free(&heard_0);
    purr_event_log_free(&heard_late);
    purr_local_free(&local);
    purr_local_free(&late);
}
