#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// How late other players see what one does: from the frame a player's key is read to the frame
// another player's view shows it. A server and two players on a loopback network, in simulated
// time, frames a 60th of a second.
//
// Between the two are the network and what the engine adds: the wait for a tick to sample the
// key, how early a client's inputs are sent to be in time (the server holds each until its tick),
// the server's own frame, and the watching player's. Inputs wait a frame at the server at the least.

typedef struct player {
    purr_client *client;
    bool key;
} player;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    *(Pad *)input = (Pad){.held = ((const player *)user)->key};
}

// What a view shows of the first player's key: its worlds' values, blended as views blend.
static float shown(const purr_view_worlds v)
{
    if (!v.current) return 0.0f;
    const float now = ((const purr_world *)v.current)->Meter.first_x;
    if (!v.previous) return now;
    const float before = ((const purr_world *)v.previous)->Meter.first_x;
    return before + (now - before) * v.alpha;
}

#define FRAME (1.0 / 60.0)
#define SETTLE 300 // Frames for both to be in the match, and their clocks to settle
#define PRESSES 40 // Key presses measured, each at another moment of a tick

typedef struct seen {
    double frames;      // From the frame the key is read to the frame the other player's view shows any of it, on the whole
    int most;           // ...and at the most
    double early;       // How long the pressing player's inputs wait at the server, in milliseconds, on the whole
    uint32_t resyncs;    // Worlds sent again, for either reason (resyncs and world_resends)
    uint32_t late;      // Ticks the server ran without the pressing player's input, once its clock had settled
} seen;

// A match of `rate` ticks a second on a network `latency` seconds each way.
static seen measure(const uint32_t rate, const double latency)
{
    purr_loopback *net = purr_loopback_create(5);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = latency});
    double now = 0.0;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = rate,
                                                                  .transports = {purr_loopback_endpoint(net, 1)}},
                                             now);
    player players[2] = {{0}, {0}};
    int frame = 0;
    seen result = {0};
    int pressed_at = -1;
    int presses = 0;
    double early = 0.0;
    int early_count = 0;
    uint32_t late_before = 0;
    // The watching player updates before the pressing one, then the server:
    // each reads what the others sent the frame before, as machines apart do
    for (; presses < PRESSES && frame < 20000; frame++) {
        now += FRAME;
        purr_loopback_set_time(net, now);
        if (frame == 0 || frame == 60) { // The one who presses joins first
            const int i = frame == 0 ? 0 : 1;
            players[i].client = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                                                                       .transport = purr_loopback_endpoint(net, (uint32_t)i + 2u),
                                                                       .server = purr_loopback_address(1),
                                                                       .sample = sample, .user = &players[i], .lead = 1,
                                                                       .lead_frame = true},
                                                   now);
        }
        // A press every 23 frames once settled, held for 10: at another moment of a tick each time
        if (frame >= SETTLE && (frame - SETTLE) % 23 == 0) {
            players[0].key = true;
            pressed_at = frame;
        }
        if (frame >= SETTLE && (frame - SETTLE) % 23 == 10) players[0].key = false;
        if (players[1].client) purr_client_update(players[1].client, now);
        purr_client_update(players[0].client, now);
        purr_server_update(server, now);
        if (frame == SETTLE) late_before = purr_client_status_of(players[0].client).late_ticks;
        if (frame >= SETTLE) {
            early += (double)purr_client_status_of(players[0].client).early_ms;
            early_count++;
        }
        if (pressed_at >= 0 && players[1].client && shown(purr_client_view(players[1].client)) > 0.0f) {
            const int took = frame - pressed_at;
            result.frames += took;
            if (took > result.most) result.most = took;
            presses++;
            pressed_at = -1;
        }
    }
    result.frames /= presses ? presses : 1;
    result.early = early / (early_count ? early_count : 1);
    for (int p = 0; p < 2; p++) {
        const purr_client_status status = purr_client_status_of(players[p].client);
        result.resyncs += status.resyncs + status.world_resends;
    }
    result.late = purr_client_status_of(players[0].client).late_ticks - late_before;
    PURR_CHECK(presses == PRESSES);
    purr_client_destroy(players[0].client);
    purr_client_destroy(players[1].client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return result;
}

// Frames, on the whole, at each tick rate and network. These are the most they may be: a change
// that makes players see each other later fails here, and one that makes it sooner lowers them.
PURR_TEST(seen_how_late_other_players_see_you)
{
    const uint32_t rates[] = {60, 30, 20};
    const double latencies[] = {0.0, 0.03};
    const double most[3][2] = {{2.0, 5.0}, {2.5, 5.5}, {3.0, 6.1}};
    for (int r = 0; r < 3; r++) {
        for (int l = 0; l < 2; l++) {
            const seen s = measure(rates[r], latencies[l]);
            PURR_CHECK(s.resyncs == 0);
            PURR_CHECK(s.late == 0); // As early as they have to be: none too late
            PURR_CHECK(s.frames <= most[r][l] + 0.01);
            // A frame at the least, and what a datagram that comes between two of the server's frames adds
            PURR_CHECK(s.early >= 16.6 && s.early <= 21.0);
        }
    }
}

// A network that delays some datagrams more than others: the inputs go as
// early as its worst moments need, so none is late, and no earlier.
PURR_TEST(seen_inputs_are_as_early_as_an_uneven_network_needs)
{
    purr_loopback *net = purr_loopback_create(11);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.04});
    double now = 0.0;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                                  .transports = {purr_loopback_endpoint(net, 1)}},
                                             now);
    player one = {0};
    one.client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                                        .server = purr_loopback_address(1), .sample = sample, .user = &one,
                                                        .lead = 1, .lead_frame = true},
                                    now);
    uint32_t late_before = 0;
    float least = 1000.0f, most = -1000.0f;
    for (int frame = 0; frame < 3600; frame++) {
        now += FRAME;
        purr_loopback_set_time(net, now);
        one.key = frame / 7 % 2 == 0;
        purr_client_update(one.client, now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(one.client);
        if (frame == 600) late_before = status.late_ticks;
        if (frame < 600) continue; // Its first ten seconds, as it finds out how uneven the network is
        if (status.early_ms < least) least = status.early_ms;
        if (status.early_ms > most) most = status.early_ms;
    }
    const purr_client_status status = purr_client_status_of(one.client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
    PURR_CHECK(status.late_ticks - late_before <= 2u); // Up to 40 ms more for a datagram is 3 ticks: it went that early
    PURR_CHECK(least >= 0.0f && most <= 100.0f);
    purr_client_destroy(one.client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// One player in a match of 20 ticks a second, on a network 30 ms each way,
// whose frames come as `every` says: how long its inputs waited at the least
// once its clock had settled, and how many came too late.
typedef struct waited {
    float least;
    uint32_t late;
    uint32_t resyncs; // Worlds sent again, for either reason
} waited;

static waited wait_with_frames(bool (*every)(int frame))
{
    purr_loopback *net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    double now = 0.0;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 20,
                                                                  .transports = {purr_loopback_endpoint(net, 1)}},
                                             now);
    player one = {0};
    one.client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                                        .server = purr_loopback_address(1), .sample = sample, .user = &one,
                                                        .lead = 1, .lead_frame = true},
                                    now);
    waited result = {.least = 1000.0f};
    uint32_t late_before = 0;
    for (int frame = 0; frame < 3600; frame++) {
        now += FRAME;
        purr_loopback_set_time(net, now);
        one.key = frame / 7 % 2 == 0;
        if (frame < 60 || every(frame)) purr_client_update(one.client, now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(one.client);
        if (frame == 1200) late_before = status.late_ticks;
        if (frame >= 1200 && status.early_ms < result.least) result.least = status.early_ms;
    }
    const purr_client_status status = purr_client_status_of(one.client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    result.late = status.late_ticks - late_before;
    result.resyncs = status.resyncs + status.world_resends;
    purr_client_destroy(one.client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return result;
}

// One player in a match of 60 ticks a second, on a network 30 ms each way,
// settled, and then one of the two machines stops for a while: `frames` of the
// player's, or of the server's. What the player's updates ran from then on,
// how far ahead of what's confirmed it was, and how long the server said its
// inputs waited, each `after` frames after both run again.
typedef struct stopped {
    uint32_t most;      // The most ticks one update ran, from when both ran again
    uint32_t furthest;  // The furthest it was ahead of what's confirmed, `after` frames later and on
    float longest;      // ...and the longest its inputs waited, and the least, in milliseconds
    float least;
    uint32_t late;      // Ticks counted as late, from when both ran again
    uint32_t again;     // ...and predicted ticks run again
    uint32_t resyncs;   // Worlds sent again, for either reason
    bool caught_up;     // Level with the server at the end
} stopped;

static stopped stop_for(const int frames, const bool server_stops, const int after)
{
    purr_loopback *net = purr_loopback_create(13);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    double now = 0.0;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                                  .transports = {purr_loopback_endpoint(net, 1)}},
                                             now);
    player one = {0};
    one.client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                                        .server = purr_loopback_address(1), .sample = sample, .user = &one,
                                                        .lead = 1, .lead_frame = true},
                                    now);
    stopped result = {.least = 1000.0f};
    purr_client_status back = {0};
    const int stop = 600; // Ten seconds in: its clock has settled
    for (int frame = 0; frame < stop + frames + 600; frame++) {
        now += FRAME;
        purr_loopback_set_time(net, now);
        one.key = frame / 7 % 2 == 0;
        const bool stopped_now = frame >= stop && frame < stop + frames;
        const purr_client_status before = purr_client_status_of(one.client);
        if (!stopped_now || server_stops) purr_client_update(one.client, now);
        if (!stopped_now || !server_stops) purr_server_update(server, now);
        if (frame < stop + frames) {
            back = purr_client_status_of(one.client);
            continue;
        }
        const purr_client_status status = purr_client_status_of(one.client);
        if (status.run_ticks - before.run_ticks > result.most) result.most = status.run_ticks - before.run_ticks;
        if (frame < stop + frames + after) continue;
        if (status.predicted_tick - status.verified_tick > result.furthest) result.furthest = status.predicted_tick - status.verified_tick;
        if (status.early_ms > result.longest) result.longest = status.early_ms;
        if (status.early_ms < result.least) result.least = status.early_ms;
    }
    const purr_client_status status = purr_client_status_of(one.client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    result.late = status.late_ticks - back.late_ticks;
    result.again = status.again_ticks - back.again_ticks;
    result.resyncs = status.resyncs + status.world_resends;
    result.caught_up = status.verified_tick + 6u > purr_server_tick(server);
    purr_client_destroy(one.client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return result;
}

// A player's machine stops for two seconds (a breakpoint, a tab that slept) and the match goes
// on. Back, it has 120 server ticks to run, 8 an update, with its clock where it should be; it
// predicts nothing until it has, and samples no input for the ticks it slept through. Those
// aren't inputs that came late, though the server says for a while that they are two seconds
// late; taking that at its word would put the player's clock two seconds ahead, past what it can sample.
PURR_TEST(seen_a_machine_that_stopped_catches_up_and_keeps_its_clock)
{
    const stopped s = stop_for(120, false, 60);
    printf("    back after two seconds, the most a player's update ran was %u ticks; a second later and on it was %u ticks ahead"
           " at the most, its inputs waiting %.0f to %.0f ms; %u counted as late, %u run again\n",
           s.most, s.furthest, (double)s.least, (double)s.longest, s.late, s.again);
    PURR_CHECK(s.resyncs == 0 && s.caught_up);
    PURR_CHECK(s.most <= 16u);
    PURR_CHECK(s.furthest <= 8u); // A round trip here is 4 ticks, and its inputs wait a frame
    PURR_CHECK(s.least >= 0.0f && s.longest <= 40.0f);
    PURR_CHECK(s.late <= 1u && s.again == 0);
}

// The server's machine stops for three seconds and drops the time: its ticks are three seconds
// behind the player's clock, past what the player can sample. The server only says the player's
// inputs wait about a second, so the player's clock must come back at once, as soon as the server
// reports its tick: a clock set by that is within what it samples. The inputs already sampled
// for the second to come are the server's, so inputs wait as ever once those have run.
PURR_TEST(seen_a_clock_far_ahead_comes_back_at_once)
{
    const stopped soon = stop_for(180, true, 15);
    const stopped s = stop_for(180, true, 90);
    printf("    the server back after three seconds, a player was %u ticks ahead of what's confirmed at the most a quarter of a"
           " second later and on; from a second and a half later, its inputs waited %.0f to %.0f ms\n",
           soon.furthest, (double)s.least, (double)s.longest);
    PURR_CHECK(s.resyncs == 0 && s.caught_up);
    PURR_CHECK(soon.furthest <= 8u);
    PURR_CHECK(s.furthest <= 8u);
    PURR_CHECK(s.least >= 0.0f && s.longest <= 40.0f);
}

// A host whose machine stops for half a second, three times: a load, a save, a browser's tab. The player who joined
// feels none of it after: the ticks the host missed run over its next few updates, so no clock is too far ahead, no
// input waits longer than before, and the match has as many ticks as time passed. Dropped, as a match nobody joined
// drops them (net_a_session_survives_a_pause), they left the player at half speed for a second after each stop.
// `slow`: a host whose every update is too long for the match for four seconds. It owes for two, then drops the rest,
// and once it's fast again it's level.
typedef struct hosted {
    uint32_t lost;    // Ticks short of the time that passed, at the end
    float longest;    // The longest the player's inputs waited, from half a second after each stop
    uint32_t slowest; // The fewest ticks the player's own prediction made in the second after a stop
    uint32_t resyncs;
    bool level;
} hosted;

static hosted host_stops(const bool session, const uint32_t rate, const int frames, const bool slow)
{
    purr_loopback *net = purr_loopback_create(17);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.004});
    double now = 0.0;
    player own = {0}, one = {0};
    purr_session *host = NULL;
    purr_server *server = NULL;
    if (session) {
        host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = rate, .sample = sample, .user = &own});
        purr_session_start(host, NULL, now);
        PURR_CHECK(purr_session_open(host, purr_loopback_endpoint(net, 1)));
    } else {
        server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = rate,
                                                        .transports = {purr_loopback_endpoint(net, 1)}}, now);
    }
    one.client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                                        .server = purr_loopback_address(1), .sample = sample, .user = &one,
                                                        .lead = 1, .lead_frame = true}, now);
    hosted result = {.slowest = UINT32_MAX};
    uint32_t began = 0, at_stop = 0;
    const int settled = 600, apart = 300, end = settled + 3 * apart + 300;
    for (int frame = 0; frame < end; frame++) {
        now += FRAME;
        purr_loopback_set_time(net, now);
        one.key = frame / 7 % 2 == 0;
        purr_client_update(one.client, now);
        const int since = frame >= settled && frame < settled + 3 * apart ? (frame - settled) % apart : apart;
        const bool stopped_now = slow ? frame >= settled && frame < settled + 240 && frame % 12 : since < frames;
        if (!stopped_now) {
            if (host) purr_session_update(host, now);
            else purr_server_update(server, now);
        }
        const uint32_t tick = host ? purr_session_status_of(host).client.verified_tick : purr_server_tick(server);
        const purr_client_status status = purr_client_status_of(one.client);
        if (frame == settled - 1) began = tick;
        if (slow) continue;
        if (since == frames) at_stop = status.predicted_tick;
        if (since == frames + 60 && status.predicted_tick - at_stop < result.slowest) result.slowest = status.predicted_tick - at_stop;
        if (since > frames + 30 && since < apart && status.early_ms > result.longest) result.longest = status.early_ms;
    }
    const uint32_t ended = host ? purr_session_status_of(host).client.verified_tick : purr_server_tick(server);
    const uint32_t passed = (uint32_t)((double)(end - settled) * FRAME * (double)rate + 0.5);
    result.lost = passed > ended - began ? passed - (ended - began) : 0u;
    const purr_client_status status = purr_client_status_of(one.client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    result.resyncs = status.resyncs + status.world_resends;
    result.level = status.verified_tick + rate / 8u > ended && status.predicted_tick >= ended && status.predicted_tick - ended < rate / 4u;
    purr_client_destroy(one.client);
    if (host) purr_session_destroy(host);
    else purr_server_destroy(server);
    purr_loopback_destroy(net);
    return result;
}

PURR_TEST(seen_a_host_that_stopped_runs_what_it_missed)
{
    const uint32_t rates[] = {30, 60};
    for (uint32_t r = 0; r < 2; r++) {
        for (uint32_t session = 0; session < 2; session++) {
            const hosted s = host_stops(session, rates[r], 30, false);
            printf("    %s at %u Hz stopped three times for half a second: %u ticks lost, the player's clock made %u ticks in the"
                   " second after at the least, its inputs waited %.0f ms at the most\n",
                   session ? "a host" : "a server", rates[r], s.lost, s.slowest, (double)s.longest);
            PURR_CHECK(s.resyncs == 0 && s.level);
            PURR_CHECK(s.lost <= 1u);
            PURR_CHECK(s.slowest >= rates[r] * 9u / 10u);
            PURR_CHECK(s.longest <= 40.0f + 1000.0f / (float)rates[r]);
        }
    }
}

// One stopped for longer than it makes up drops the rest, as before
PURR_TEST(seen_a_host_that_stopped_for_long_drops_the_rest)
{
    for (uint32_t session = 0; session < 2; session++) {
        const hosted s = host_stops(session, 60, 120, false);
        printf("    %s stopped three times for two seconds: %u ticks lost\n", session ? "a host" : "a server", s.lost);
        PURR_CHECK(s.resyncs == 0 && s.level);
        PURR_CHECK(s.lost >= 3u * 78u && s.lost <= 3u * 92u); // Of 120 each time, half a second's and an update's are run
        const hosted slow = host_stops(session, 60, 0, true);
        printf("    %s whose updates were 200 ms apart for four seconds: %u ticks lost\n", session ? "a host" : "a server", slow.lost);
        PURR_CHECK(slow.resyncs == 0 && slow.level);
    }
}

typedef struct recovering_player {
    bool key;
    int frame;
    int sampled_at;
    int sample_gap;
    uint32_t sampled_tick;
    bool sampled;
} recovering_player;

static void sample_recovering(void *user, const uint32_t tick, void *input)
{
    recovering_player *p = user;
    if (p->sampled) PURR_CHECK(tick > p->sampled_tick); // Sent inputs must never be replaced or sampled again
    if (p->sampled && p->frame >= 600 && p->frame - p->sampled_at > p->sample_gap) {
        p->sample_gap = p->frame - p->sampled_at;
    }
    p->sampled = true;
    p->sampled_tick = tick;
    p->sampled_at = p->frame;
    *(Pad *)input = (Pad){.held = p->key};
}

// A server pause of 0.8 s, of which the server makes up half a second, is short enough that the client can still
// sample every input.
// Recover its excess lead promptly without turning that remote lag into a local input freeze.
// Keep changing the key through recovery, then measure a fresh press two seconds after resuming.
// Repeat on the same connection to catch leftover correction state and tick-phase differences.
PURR_TEST(seen_a_short_server_stall_recovers_without_freezing_own_input)
{
    const uint32_t rates[] = {60, 30};
    const purr_net_conditions conditions[] = {{.latency = 0.03}, {.latency = 0.08, .jitter = 0.01, .loss = 0.03}};
    for (uint32_t r = 0; r < 2; r++) {
        for (uint32_t network = 0; network < 2; network++) {
            const uint32_t rate = rates[r];
            purr_loopback *net = purr_loopback_create(42);
            purr_loopback_set_conditions(net, conditions[network]);
            purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = rate,
                .transports = {purr_loopback_endpoint(net, 1)}}, 0.0);
            recovering_player p = {0};
            purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
                .sample = sample_recovering, .user = &p, .lead = 1, .lead_frame = true}, 0.0);
            PURR_REQUIRE(server && client);
            double now = 0.0;
            for (int episode = 0; episode < 2; episode++) {
                const int stop = 600 + episode * 600, resume = stop + 48, press = resume + 120;
                int own_pending = -1, own_most = 0, server_seen = -1;
                float early_most = 0.0f;
                uint32_t late_before = 0;
                uint32_t predicted_before = 0;
                for (int frame = episode ? 948 : 0; frame < resume + 300; frame++) {
                    now += FRAME;
                    purr_loopback_set_time(net, now);
                    p.frame = frame;
                    const bool key = frame < resume + 90 ? frame / 13 % 2 == 0 : frame >= press;
                    if (key != p.key && frame >= stop) {
                        PURR_CHECK(own_pending < 0);
                        own_pending = frame;
                    }
                    p.key = key;
                    purr_client_update(client, now);
                    if (frame < stop || frame >= resume) purr_server_update(server, now);
                    const purr_client_status status = purr_client_status_of(client);
                    if (frame == stop - 1) late_before = status.late_ticks;
                    if (frame >= stop) {
                        PURR_CHECK(status.predicted_tick >= predicted_before);
                        PURR_CHECK(status.delay_ticks == 0);
                        if (own_pending >= 0) {
                            const float x = shown(purr_client_view(client));
                            if ((key && x > 0.0f) || (!key && x < 100.0f)) {
                                const int took = frame - own_pending;
                                if (took > own_most) own_most = took;
                                own_pending = -1;
                            }
                        }
                    }
                    predicted_before = status.predicted_tick;
                    const float server_x = ((const purr_world *)purr_server_world(server))->Meter.first_x;
                    if (frame == press - 1) PURR_CHECK(server_x == 0.0f);
                    if (frame >= press) {
                        if (server_seen < 0 && server_x > 0.0f) server_seen = frame;
                        if (status.early_ms > early_most) early_most = status.early_ms;
                    }
                }
                const purr_client_status status = purr_client_status_of(client);
                printf("    %u Hz, %.0f ms/way, stall %d: fresh press took %d frames at server;"
                       " own response %d, sample gap %d frames; later input wait <=%.0f ms, %u late\n",
                       rate, conditions[network].latency * 1000.0, episode + 1, server_seen - press, own_most, p.sample_gap,
                       (double)early_most, status.late_ticks - late_before);
                PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
                PURR_CHECK(status.verified_tick + rate / 4u > purr_server_tick(server));
                PURR_CHECK(own_pending < 0 && own_most <= (int)(180u / rate));
                PURR_CHECK(p.sample_gap <= (int)(120u / rate) + 1);
                PURR_CHECK(server_seen >= press && server_seen - press <= 9 + (int)(180u / rate));
                PURR_CHECK(early_most <= 150.0f);
                PURR_CHECK(status.late_ticks - late_before <= (network ? 4u : 0u));
            }
            purr_client_destroy(client);
            purr_server_destroy(server);
            purr_loopback_destroy(net);
        }
    }
}

// A connection slower than the prediction window isn't a server whose clock stopped: its answers
// took that long too, so a clock set from them would still be past the window, and the existing
// clock mustn't come back. Fresh packets passing older ones still on their way must not move
// the server's last known tick back.
PURR_TEST(seen_delayed_and_reordered_answers_do_not_reset_a_running_clock)
{
    purr_loopback *net = purr_loopback_create(14);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    double now = 0.0;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                                  .transports = {purr_loopback_endpoint(net, 1)}}, now);
    player one = {0};
    one.client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                                        .server = purr_loopback_address(1), .sample = sample, .user = &one,
                                                        .lead = 1, .lead_frame = true}, now);
    PURR_REQUIRE(server && one.client);
    uint32_t furthest = 0;
    uint32_t longest_answer = 0;
    uint32_t heard = 0;
    for (int frame = 0; frame < 1200; frame++) {
        if (frame == 600) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 1.2, .jitter = 0.15});
        if (frame == 900) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
        now += FRAME;
        purr_loopback_set_time(net, now);
        const purr_client_status before = purr_client_status_of(one.client);
        purr_client_update(one.client, now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(one.client);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED || frame < SETTLE);
        PURR_CHECK(status.server_tick >= heard);
        heard = status.server_tick;
        if (frame >= 600 && frame < 900) {
            PURR_CHECK(status.predicted_tick >= before.predicted_tick);
            const uint32_t ahead = status.predicted_tick - status.verified_tick;
            if (ahead > furthest) furthest = ahead;
            if (status.answer_ms > longest_answer) longest_answer = status.answer_ms;
        }
    }
    const purr_client_status status = purr_client_status_of(one.client);
    printf("    with delayed and reordered answers, a running client reached %u ticks ahead of what's confirmed, its longest"
           " answer took %u ms, and its clock never came back\n", furthest, longest_answer);
    PURR_CHECK(furthest >= 60u && longest_answer >= 2400u);
    PURR_CHECK(status.resyncs == 0 && status.world_resends == 0 && status.verified_tick + 6u > purr_server_tick(server));
    purr_client_destroy(one.client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// How far ahead of what's confirmed one player of a match ran, in ticks: before the server ever stopped, and
// from two seconds after it ran again, each of the two times it stopped.
typedef struct ahead {
    uint32_t settled_least, settled_most;
    uint32_t least[2], most[2];
    int back[2];     // Frames from when the server ran again until the player was within the bound for good
    uint32_t late[2]; // Ticks the server ran without its input, from when it stopped to three seconds after
} ahead;

// A server that stops for more than it runs in one update (8 ticks) and over the next few (half a second's) drops
// the rest of the time, and a client's clock doesn't: from then on the client runs that much further ahead of what's confirmed, and shows what the
// server alone decides that much later. A client that sends inputs loses it by what the server says of their
// wait and by its timed answers. One that sends none has no input's wait to go by, and loses it by the timed
// answers alone, which every client is sent: what its clock is past the lead a join sets, where that's over a
// tenth of a second and two ticks, goes at half speed to a tick over. So whatever stops the server and however
// often, such a client is left that bound ahead of a join's lead at the most, and never under it.
//
// One match, the server stopping twice for a second (the second time finds the clock the first left), a
// player who sends no input and one who sends inputs beside it. The one who sends inputs goes as it went before
// the other lost anything. Pin its clock with the extra join tick when the trip exceeds the lead.
PURR_TEST(seen_a_client_that_sends_no_input_loses_what_a_server_that_stopped_put_it_ahead)
{
    const uint32_t rates[] = {30, 60};
    const double latencies[] = {0.0, 0.03};
    // The player who sends inputs, at each rate and network: ticks ahead before the server stopped (least, most),
    // then after each stop, from two seconds on (least, most) and the frames until it was within the bound for
    // good. Taken with the session as it was before a player who sends none lost anything, and the same since.
    static const struct {
        uint32_t settled[2];
        uint32_t after[2][2];
        int back[2];
    } as_it_was[2][2] = {
        {{{1, 1}, {{1, 2}, {1, 2}}, {19, 21}}, {{2, 3}, {{4, 4}, {4, 4}}, {18, 26}}},
        {{{2, 2}, {{2, 3}, {2, 3}}, {35, 35}}, {{5, 5}, {{5, 5}, {5, 5}}, {37, 37}}},
    };
    for (uint32_t r = 0; r < 2; r++) {
        for (uint32_t l = 0; l < 2; l++) {
            const uint32_t rate = rates[r];
            const uint32_t bound = rate / 10u > 2u ? rate / 10u : 2u; // A tenth of a second of ticks, two at the least
            purr_loopback *net = purr_loopback_create(29);
            purr_loopback_set_conditions(net, (purr_net_conditions){.latency = latencies[l]});
            double now = 0.0;
            purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = rate,
                .transports = {purr_loopback_endpoint(net, 1)}}, now);
            player sends = {0};
            sends.client = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
                .sample = sample, .user = &sends, .lead = 1, .lead_frame = true}, now);
            purr_client *watches = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                .transport = purr_loopback_endpoint(net, 3), .server = purr_loopback_address(1),
                .lead = 1, .lead_frame = true}, now); // No `sample`: it sends no input
            PURR_REQUIRE(server && sends.client && watches);
            purr_client *const clients[2] = {watches, sends.client};
            ahead seen[2] = {{.settled_least = UINT32_MAX, .least = {UINT32_MAX, UINT32_MAX}},
                             {.settled_least = UINT32_MAX, .least = {UINT32_MAX, UINT32_MAX}}};
            uint32_t predicted[2] = {0, 0};
            uint32_t late_before[2] = {0, 0};
            for (int frame = 0; frame < 2100; frame++) {
                now += FRAME;
                purr_loopback_set_time(net, now);
                sends.key = frame / 7 % 2 == 0;
                const int episode = frame < 1200 ? 0 : 1;
                const int stop = 600 + episode * 600, resume = stop + 60;
                purr_client_update(watches, now);
                purr_client_update(sends.client, now);
                if (frame < stop || frame >= resume) purr_server_update(server, now);
                for (int p = 0; p < 2; p++) {
                    const purr_client_status status = purr_client_status_of(clients[p]);
                    PURR_CHECK(status.delay_ticks == 0);
                    PURR_CHECK(status.predicted_tick >= predicted[p]); // No tick is taken back as its clock loses time
                    predicted[p] = status.predicted_tick;
                    const uint32_t lead = status.predicted_tick - status.verified_tick;
                    ahead *a = &seen[p];
                    if (frame >= 480 && frame < 600) {
                        if (lead < a->settled_least) a->settled_least = lead;
                        if (lead > a->settled_most) a->settled_most = lead;
                    }
                    if (frame == stop - 1) late_before[p] = status.late_ticks;
                    if (frame >= resume && frame < resume + 300 && lead > a->settled_most + bound) a->back[episode] = frame - resume + 1;
                    if (frame >= resume + 120 && frame < resume + 300) {
                        if (lead < a->least[episode]) a->least[episode] = lead;
                        if (lead > a->most[episode]) a->most[episode] = lead;
                    }
                    if (frame == resume + 180) a->late[episode] = status.late_ticks - late_before[p];
                }
            }
            for (int p = 0; p < 2; p++) {
                const purr_client_status status = purr_client_status_of(clients[p]);
                const ahead *a = &seen[p];
                printf("    %u Hz, %.0f ms/way, the player who %s: %u to %u ticks ahead before the server stopped; after it stopped"
                       " once, %u to %u from two seconds on (within %u of before for good after %d frames, %u late); after twice,"
                       " %u to %u (%d frames, %u late)\n", rate, latencies[l] * 1000.0, p ? "sends inputs" : "sends none",
                       a->settled_least, a->settled_most, a->least[0], a->most[0], bound, a->back[0], a->late[0],
                       a->least[1], a->most[1], a->back[1], a->late[1]);
                PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
                PURR_CHECK(status.verified_tick + rate / 4u > purr_server_tick(server));
            }
            // The one who sends none: back within the bound two seconds after each stop, the second as the first,
            // and never under the lead it joined with
            for (int episode = 0; episode < 2; episode++) {
                PURR_CHECK(seen[0].most[episode] <= seen[0].settled_most + bound);
                PURR_CHECK(seen[0].least[episode] >= seen[0].settled_least);
                PURR_CHECK(seen[0].back[episode] <= 120);
            }
            // The one who sends inputs: as it was, to the tick and the frame, and none of its inputs late
            PURR_CHECK(seen[1].settled_least == as_it_was[r][l].settled[0] && seen[1].settled_most == as_it_was[r][l].settled[1]);
            for (int episode = 0; episode < 2; episode++) {
                PURR_CHECK(seen[1].least[episode] == as_it_was[r][l].after[episode][0]);
                PURR_CHECK(seen[1].most[episode] == as_it_was[r][l].after[episode][1]);
                PURR_CHECK(seen[1].back[episode] == as_it_was[r][l].back[episode]);
                PURR_CHECK(seen[1].late[episode] == 0);
            }
            purr_client_destroy(sends.client);
            purr_client_destroy(watches);
            purr_server_destroy(server);
            purr_loopback_destroy(net);
        }
    }
}

static bool every_other(const int frame) { return frame % 2 == 0; }
static bool but_one_in_97(const int frame) { return frame % 97 != 0; }

// A machine with longer frames keeps its inputs one of its own frames early (a 30th of a second at 30 fps).
PURR_TEST(seen_inputs_wait_a_frame_of_the_machine_that_sends_them)
{
    const waited w = wait_with_frames(every_other);
    PURR_CHECK(w.resyncs == 0 && w.late == 0);
    PURR_CHECK(w.least >= 33.0f && w.least <= 50.0f); // Never a tick, which is 50 ms here
}

// A frame that never came is what the wait is for: its input goes a frame later, still in time.
PURR_TEST(seen_a_frame_that_never_came_makes_no_input_late)
{
    const waited w = wait_with_frames(but_one_in_97);
    PURR_CHECK(w.resyncs == 0 && w.late == 0);
    PURR_CHECK(w.least >= 0.0f && w.least <= 50.0f);
}
