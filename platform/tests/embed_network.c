// The match's network from the other program (purr/embed.h), with no Unity: platform/tests/embed_network.purr through
// the embed, as the program it's inside of runs it, with this file standing for that program's network. The embed's
// state is the process's, so one end of each match is the embed and the other is the engine's own server or client
// of the same game (purr/session.h), which is what the embed's datagrams have to be to: a host with players of
// another machine's, and a player of another machine's host. Between the two is a carrier of the test's own, in made-up
// time, which loses datagrams, delays them and so hands them over out of order.

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/gate.h"
#include "purr/platform.h"
#include "purr/run.h"
#include "purr/session.h"
#include "purr/share.h"
#include "purr_test.h"

// ---------------------------------------------------------------------------
// What the game's view saw of the match at each frame, by the tick it saw (embed_network.purr's Show)

#define TICKS 4096

typedef struct tally {
    int joined, left, held, bumps, weight;
    bool has;
} tally;

static tally seen_at[TICKS];
static int seen_last = -1; // The tick the last frame saw, -1 for none

void Seen(const int ticks, const int joined, const int left, const int held, const int bumps, const int weight)
{
    seen_last = ticks;
    if (ticks >= 0 && ticks < TICKS) seen_at[ticks] = (tally){joined, left, held, bumps, weight, true};
}

// What the host's world has of what the program's network calls its players (embed_network.purr's Number)
static int numbered_sum = -1, numbered[6];

void Numbered(const int sum, const int a, const int b, const int c, const int d, const int e, const int f)
{
    numbered_sum = sum;
    numbered[0] = a; numbered[1] = b; numbered[2] = c; numbered[3] = d; numbered[4] = e; numbered[5] = f;
}

// Who is in the match by the world itself, a bit for each place
static int present_now;

void Present(const int players)
{
    present_now = players;
}

// How far off the match every player was drawn, over the frames since the test set it to 0
static double off_match;

void Walked(const float drawn, const float plain)
{
    off_match += drawn > plain ? (double)(drawn - plain) : (double)(plain - drawn);
}

// The seed of the match the last frame saw
static int seeded = -1;

void Seeded(const int seed)
{
    seeded = seed;
}

// What each tick costs, embed_network.purr's Costly
static uint64_t burn_ns;

void Burn(void)
{
    if (!burn_ns) return;
    for (const uint64_t until = purr_time_now_ns() + burn_ns; purr_time_now_ns() < until;) {
    }
}

static tally seen(void)
{
    return seen_last >= 0 && seen_last < TICKS ? seen_at[seen_last] : (tally){0};
}

// ---------------------------------------------------------------------------
// The carrier: datagrams between the embed and the ends this file makes (each a number, which is the peer the embed
// knows it by), each lost or late as its conditions say, by a generator that repeats

#define FLIGHTS 8192u
#define ENDS 4u
#define SERVER_END 1u // The end a match the embed joins is hosted at

typedef struct flight {
    double at;      // When it arrives
    uint32_t order; // ...and its place among all that were sent
    uint32_t end;   // The end it's from, or for
    bool to_embed;
    uint32_t size;
    uint8_t data[PURR_NET_MTU];
} flight;

static struct {
    flight *flights;
    uint32_t count, sent, lost, late;
    double now, latency, jitter, loss;
    uint64_t random;
    uint32_t last_order[2][ENDS];  // The latest sent of those handed over, each way and end: one before it is late
    uint32_t longest[2][ENDS];     // The longest datagram carried, to the embed (1) or from it (0), by end
    uint32_t over;                 // Datagrams longer than a session ever sends
} carrier;

static double chance(void)
{
    carrier.random ^= carrier.random << 13;
    carrier.random ^= carrier.random >> 7;
    carrier.random ^= carrier.random << 17;
    return (double)(carrier.random >> 11) / 9007199254740992.0;
}

static void carrier_start(const double latency, const double jitter, const double loss)
{
    free(carrier.flights);
    memset(&carrier, 0, sizeof carrier);
    carrier.flights = malloc(FLIGHTS * sizeof *carrier.flights);
    carrier.latency = latency;
    carrier.jitter = jitter;
    carrier.loss = loss;
    carrier.random = UINT64_C(0x9E3779B97F4A7C15);
}

static void carry(const bool to_embed, const uint32_t end, const void *data, const uint32_t size)
{
    if (end >= ENDS || !size) return;
    if (size > PURR_NET_MTU) {
        carrier.over++;
        return;
    }
    carrier.sent++;
    if (size > carrier.longest[to_embed][end]) carrier.longest[to_embed][end] = size;
    if (chance() < carrier.loss) {
        carrier.lost++;
        return;
    }
    if (carrier.count == FLIGHTS) return;
    flight *f = &carrier.flights[carrier.count++];
    *f = (flight){.at = carrier.now + carrier.latency + carrier.jitter * chance(), .order = carrier.sent, .end = end,
                  .to_embed = to_embed, .size = size};
    memcpy(f->data, data, size);
}

// The next datagram that has arrived, for the embed (from any end) or for `end`: the earliest first.
static bool arrive(const bool to_embed, const uint32_t end, flight *out)
{
    uint32_t best = UINT32_MAX;
    for (uint32_t i = 0; i < carrier.count; i++) {
        const flight *f = &carrier.flights[i];
        if (f->to_embed != to_embed || (!to_embed && f->end != end) || f->at > carrier.now) continue;
        if (best == UINT32_MAX || f->at < carrier.flights[best].at
            || (f->at == carrier.flights[best].at && f->order < carrier.flights[best].order)) best = i;
    }
    if (best == UINT32_MAX) return false;
    *out = carrier.flights[best];
    carrier.flights[best] = carrier.flights[--carrier.count];
    uint32_t *last = &carrier.last_order[to_embed][out->end];
    if (out->order < *last) carrier.late++;
    else *last = out->order;
    return true;
}

// An end's transport, for the engine's own client or server: the embed is at one address to it
static uint32_t end_numbers[ENDS] = {0, 1, 2, 3};
static const purr_address embed_at = {.kind = PURR_ADDRESS_NETWORK, .host = 9000u, .port = 0u};

static void end_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)to;
    carry(true, *(const uint32_t *)self, data, size);
}

static uint32_t end_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    for (flight f; arrive(false, *(const uint32_t *)self, &f);) {
        if (f.size > capacity) continue;
        memcpy(data, f.data, f.size);
        *from = embed_at;
        return f.size;
    }
    return 0u;
}

static purr_transport end_transport(const uint32_t end, const uint32_t datagram)
{
    return (purr_transport){.self = &end_numbers[end], .send = end_send, .receive = end_receive, .datagram = datagram};
}

// ---------------------------------------------------------------------------
// The other program: what it does around each frame (purr/embed.h says the order), and the ends of the match

static struct {
    purr_embed *e;
    purr_embed_input input;
    purr_embed_network state;    // As the last frame left it
    purr_client *clients[ENDS];  // The engine's own players of a match the embed hosts, by their end
    bool held[ENDS];             // ...and whether each holds space
    purr_server *server;         // The engine's own host of a match the embed joins
    tally served_at[TICKS];      // ...and its world after each tick
    int served_last;
    const uint8_t *out_last;     // Where the last batch taken was...
    uint32_t out_moved, batches; // ...and how often one was somewhere else
    uint32_t agreed, differed;   // A player's confirmed world against the host's at the same tick
    uint8_t batch[1u << 20];
} bench;

static char program[] = "embed";

static void bench_start(int argc, char **argv, const double latency, const double jitter, const double loss)
{
    memset(&bench, 0, offsetof(__typeof__(bench), batch));
    memset(seen_at, 0, sizeof seen_at);
    seen_last = bench.served_last = -1;
    carrier_start(latency, jitter, loss);
    bench.e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = argc, .argv = argv});
    if (bench.e) purr_embed_network_of(bench.e, &bench.state);
}

static void bench_end(void)
{
    for (uint32_t i = 0; i < ENDS; i++) purr_client_destroy(bench.clients[i]);
    if (bench.server) purr_server_destroy(bench.server);
    purr_embed_destroy(bench.e);
    memset(&bench, 0, offsetof(__typeof__(bench), batch));
    free(carrier.flights);
    carrier.flights = NULL;
    carrier.count = 0;
}

// What the match wrote since the last taking, sent as the network is: to the peer a host's record names, or to the
// host this machine joined
static void take(void)
{
    uint32_t size = 0;
    const uint8_t *records = purr_embed_network_out(bench.e, &size);
    if (!records) return;
    if (bench.out_last && records != bench.out_last) bench.out_moved++;
    bench.out_last = records;
    bench.batches++;
    for (uint32_t at = 0; at + 8u <= size;) {
        uint32_t head[2];
        memcpy(head, records + at, sizeof head);
        PURR_CHECK(head[1] > 0u && head[1] <= size - at - 8u);
        if (!head[1] || head[1] > size - at - 8u) break;
        carry(false, bench.state.ask == PURR_EMBED_NETWORK_JOIN ? SERVER_END : head[0], records + at + 8u, head[1]);
        at += 8u + ((head[1] + 3u) & ~3u);
    }
}

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    *(Keys *)input = (Keys){.space = *(const bool *)user};
}

static void join_as(const uint32_t end, const uint32_t datagram)
{
    bench.clients[end] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = end_transport(end, datagram),
                                                                .server = embed_at, .sample = sample, .user = &bench.held[end],
                                                                .lead = 2},
                                            carrier.now);
}

// One frame of a 60th of a second, as the other program runs one
static void step(void)
{
    carrier.now += 1.0 / 60.0;
    purr_embed_network_of(bench.e, &bench.state); // The network as it is now: a test may have changed it since the frame
    uint32_t size = 0, count = 0;
    for (flight f; size + 8u + PURR_NET_MTU <= sizeof bench.batch && arrive(true, 0u, &f);) {
        const uint32_t head[2] = {f.end, f.size};
        memcpy(bench.batch + size, head, sizeof head);
        memcpy(bench.batch + size + 8u, f.data, f.size);
        memset(bench.batch + size + 8u + f.size, 0, ((f.size + 3u) & ~3u) - f.size);
        size += 8u + ((f.size + 3u) & ~3u);
        count++;
    }
    if (count) {
        const uint32_t took = purr_embed_network_in(bench.e, bench.state.serial, bench.batch, size);
        PURR_CHECK(took == (bench.state.ask == PURR_EMBED_NETWORK_IDLE ? 0u : count));
    }
    purr_embed_frame(bench.e, 1.0f / 60.0f, &bench.input, 800.0f, 600.0f);
    take();
    purr_embed_network_of(bench.e, &bench.state);
    for (uint32_t i = 0; i < ENDS; i++) {
        purr_client *c = bench.clients[i];
        if (!c) continue;
        purr_client_update(c, carrier.now);
        // Its confirmed world is the host's of the same tick, as the host's own views saw that one
        const purr_world *world = purr_client_verified_world(c);
        const int tick = world ? world->Tally.ticks : -1;
        if (tick < 0 || tick >= TICKS || !seen_at[tick].has) continue;
        const tally *host = &seen_at[tick];
        const bool same = world->Tally.joined == host->joined && world->Tally.left == host->left
                          && world->Tally.held == host->held && world->Tally.bumps == host->bumps;
        if (same) bench.agreed++;
        else bench.differed++;
    }
    if (bench.server) {
        purr_server_update(bench.server, carrier.now);
        const purr_world *world = purr_server_world(bench.server);
        const int tick = world->Tally.ticks;
        bench.served_last = tick;
        if (tick >= 0 && tick < TICKS) {
            // (Its list is in the world's heap, which only the game's own code reads: the views' count stands for it)
            bench.served_at[tick] = (tally){world->Tally.joined, world->Tally.left, world->Tally.held, world->Tally.bumps,
                                            3000, true};
        }
    }
}

// Frames until `condition`, for `seconds` of them at the most
#define RUN_UNTIL(seconds, condition) \
    do { \
        const double run_until = carrier.now + (seconds); \
        while (!(condition) && carrier.now < run_until) step(); \
    } while (0)

static void run(const double seconds)
{
    RUN_UNTIL(seconds, false);
}

static purr_embed_status status(void)
{
    purr_embed_status s;
    purr_embed_status_of(bench.e, &s);
    return s;
}

static void hold_space(const bool held)
{
    // Space comes after the 26 letters and 10 digits, in purr_keyboard's order
    if (held) bench.input.keys[36 / 8] |= (uint8_t)(1u << 36 % 8);
    else bench.input.keys[36 / 8] &= (uint8_t)~(1u << 36 % 8);
}

// What the game and its host said so far, as the other program reads it (purr_embed_log_next): a line each, the game's
// with "game: " before it, the host's notices of what another machine did with "notice: " and the host's problems
// with "problem: "
static char heard[1u << 16];
static size_t heard_size;

static bool said(const char *part)
{
    for (purr_embed_said line; purr_embed_log_next(NULL, &line);) {
        const char *kind = line.kind == PURR_EMBED_LOG_GAME ? "game: " : line.kind == PURR_EMBED_LOG_NOTICE ? "notice: " : "problem: ";
        const int n = snprintf(heard + heard_size, sizeof heard - heard_size, "%s%s\n", kind, line.text);
        if (n > 0 && (size_t)n < sizeof heard - heard_size) heard_size += (size_t)n;
        else heard[heard_size] = '\0';
    }
    return strstr(heard, part) != NULL;
}

static void said_nothing_yet(void)
{
    (void)said("");
    heard_size = 0;
    heard[0] = '\0';
}

// ---------------------------------------------------------------------------

// A match the embed hosts, with two players of other machines: one whose network carries anything, and one whose
// network carries 900 bytes. The embed's own carries 1,023.
static void hosted(const double latency, const double jitter, const double loss)
{
    char network[] = "--network", bytes[] = "1023", host[] = "--host";
    char *argv[] = {program, network, bytes, host};
    numbered_sum = -1;
    memset(numbered, 0, sizeof numbered);
    bench_start(4, argv, latency, jitter, loss);
    PURR_REQUIRE(bench.e != NULL);
    purr_embed_network_self(bench.e, 79u); // Before its match's first tick: its own player joins as 79
    step(); // The program can supply its authenticator before the first frame opens the match.
    PURR_CHECK(bench.state.supplied && bench.state.datagram == 1023u);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.serial != 0u);
    PURR_CHECK(bench.state.port == PURR_DEFAULT_PORT);
    const uint32_t serial = bench.state.serial;
    run(0.1);
    PURR_CHECK(status().server && status().open && status().state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status().room[0] == '\0'); // Until the program says what it's joined by
    purr_embed_network_address(bench.e, serial, "here:7777\tand no further");
    run(0.05);
    PURR_CHECK(strcmp(status().room, "here:7777") == 0); // Cut at the first character that isn't printable

    join_as(1u, 0u);
    join_as(2u, 900u);
    RUN_UNTIL(loss > 0.0 ? 10.0 : 3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED
                                           && purr_client_status_of(bench.clients[2]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(bench.clients[2]).state == PURR_SESSION_CONNECTED);
    RUN_UNTIL(2.0, seen().joined == 3);
    PURR_CHECK(seen().joined == 3 && seen().left == 0 && seen().weight == 3000);

    // What the program's network calls each player is in the match's world, on every machine: a player of another
    // machine by the peer its datagrams come from, there as its join was heard (the game added them up then);
    // the host's own by what the program said, which it said after that player joined; nothing for nobody
    const uint32_t mine = status().player, first = purr_client_status_of(bench.clients[1]).player.id,
                   second = purr_client_status_of(bench.clients[2]).player.id;
    PURR_CHECK(mine && first && second && mine <= 6u && first <= 6u && second <= 6u);
    RUN_UNTIL(1.0, numbered[first - 1u] && numbered[second - 1u]); // (The game's system reads them the tick after)
    PURR_CHECK(numbered_sum == 79 + 1 + 2 && numbered[mine - 1u] == 79 && numbered[first - 1u] == 1 && numbered[second - 1u] == 2);
    PURR_CHECK(present_now == (1 << (mine - 1u) | 1 << (first - 1u) | 1 << (second - 1u)));
    purr_embed_network_self(bench.e, 77u);
    RUN_UNTIL(2.0, numbered[mine - 1u] == 77);
    PURR_CHECK(numbered_sum == 79 + 1 + 2 && numbered[mine - 1u] == 77 && numbered[first - 1u] == 1 && numbered[second - 1u] == 2);
    for (uint32_t end = 1u; end <= 2u; end++) {
        const purr_world *theirs = NULL;
        RUN_UNTIL(2.0, (theirs = purr_client_verified_world(bench.clients[end])) != NULL && theirs->Tally.numbers.at[mine - 1u] == 77);
        PURR_REQUIRE(theirs != NULL);
        PURR_CHECK(theirs->Tally.numbered == 79 + 1 + 2);
        PURR_CHECK(theirs->Tally.present == present_now); // Those who joined before it too, whose joins it never heard
        for (uint32_t i = 0; i < 6u; i++) {
            PURR_CHECK(theirs->Tally.numbers.at[i] == (i + 1u == mine ? 77 : i + 1u == first ? 1 : i + 1u == second ? 2 : 0));
        }
    }
    // A number names one player: said for another, the player that had it has none (and none again when the first
    // is said another)
    purr_embed_network_self(bench.e, 2u);
    RUN_UNTIL(2.0, numbered[mine - 1u] == 2);
    PURR_CHECK(numbered[mine - 1u] == 2 && numbered[first - 1u] == 1 && numbered[second - 1u] == 0);
    purr_embed_network_self(bench.e, 77u);
    RUN_UNTIL(2.0, numbered[mine - 1u] == 77);
    PURR_CHECK(numbered[mine - 1u] == 77 && numbered[first - 1u] == 1 && numbered[second - 1u] == 0);

    // A player's input reaches the host's world: about a second of ticks with space held
    const int before = seen().held;
    bench.held[1] = true;
    run(1.0);
    bench.held[1] = false;
    run(1.0);
    PURR_CHECK(seen().held - before >= 50 && seen().held - before <= 70);
    // ...and so does the host's own
    const int own = seen().held;
    hold_space(true);
    run(0.5);
    hold_space(false);
    run(0.5);
    PURR_CHECK(seen().held - own >= 25 && seen().held - own <= 35);

    // Both play: their confirmed worlds are the host's, tick for tick, with no world sent again
    for (uint32_t i = 1; i <= 2; i++) {
        const purr_client_status s = purr_client_status_of(bench.clients[i]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED && s.resyncs == 0 && s.world_resends == 0u);
        PURR_CHECK(s.verified_tick + 40u > (uint32_t)seen_last);
    }
    PURR_CHECK(bench.agreed > 300u && bench.differed == 0u);

    // No datagram is longer than its connection carries: the lesser of the two ends'. The first player's network
    // carries anything and the embed's 1,023; the second's carries 900. A world goes in parts 200 bytes under that.
    PURR_CHECK(carrier.over == 0u);
    PURR_CHECK(carrier.longest[0][1] <= 1023u && carrier.longest[0][1] >= 823u);
    PURR_CHECK(carrier.longest[1][1] <= 1023u);
    PURR_CHECK(carrier.longest[0][2] <= 900u && carrier.longest[0][2] >= 700u);
    PURR_CHECK(carrier.longest[1][2] <= 900u);
    if (loss > 0.0) PURR_CHECK(carrier.lost > 50u && carrier.late > 50u); // It was a bad network

    // A player that leaves says so, and is gone at once
    purr_client_destroy(bench.clients[1]);
    bench.clients[1] = NULL;
    RUN_UNTIL(loss > 0.0 ? 6.0 : 0.5, seen().left == 1 && !(present_now & 1 << (first - 1u))); // (The tick after, as above)
    PURR_CHECK(seen().left == 1);
    PURR_CHECK(present_now == (1 << (mine - 1u) | 1 << (second - 1u)) && numbered[first - 1u] == 1);
    // ...and so is one whose connection the program's network lost, which says nothing itself: well before the
    // five seconds its silence would take. A peer nobody plays from is nobody, and so is another network's.
    PURR_CHECK(!purr_embed_network_peer(bench.e, serial, 3u, false));
    PURR_CHECK(!purr_embed_network_peer(bench.e, serial + 1u, 2u, false));
    PURR_CHECK(purr_embed_network_peer(bench.e, serial, 2u, true)); // Made: which changes nothing
    run(0.2);
    PURR_CHECK(seen().left == 1);
    // This game's matches don't change hands (its settings have no hostMigration): the state says so, and nobody
    // is named to take one over, whatever the program asks (embed_migrate.c has a game whose matches do)
    purr_embed_network state;
    purr_embed_network_of(bench.e, &state);
    PURR_CHECK(state.ask == PURR_EMBED_NETWORK_HOST && !state.migrates && !state.moved);
    PURR_CHECK(!purr_embed_network_place(bench.e, serial, 2u, "to2"));
    PURR_CHECK(purr_embed_network_place(bench.e, serial, 2u, NULL)); // Nobody, which is as it was
    PURR_CHECK(purr_embed_network_peer(bench.e, serial, 2u, false));
    purr_client_destroy(bench.clients[2]);
    bench.clients[2] = NULL;
    while (arrive(true, 0u, &(flight){0})) {
    }
    RUN_UNTIL(0.5, seen().left == 2);
    PURR_CHECK(seen().left == 2);
    PURR_CHECK(!purr_embed_network_peer(bench.e, serial, 2u, false)); // Gone already

    // The batches were written where they were: nothing was allocated for a datagram once a frame's had room (two
    // players' worlds at once is the most a frame held, and the room doubled to it)
    PURR_CHECK(bench.batches > 150u && bench.out_moved <= 2u);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.serial == serial); // One match, one asking
    bench_end();
}

PURR_TEST(embed_network_hosts_a_match_on_what_the_program_carries)
{
    hosted(0.0, 0.0, 0.0);
}

PURR_TEST(embed_network_hosts_a_match_on_a_network_that_drops_reorders_and_delays)
{
    hosted(0.04, 0.03, 0.1);
}

// A program that ends a match and starts another asks what the second is joined by before its first frame
PURR_TEST(embed_network_a_match_started_after_another_is_not_in_its_room)
{
    char network[] = "--network", bytes[] = "1023", host[] = "--host";
    char *argv[] = {program, network, bytes, host};
    bench_start(4, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    step();
    purr_embed_network_address(bench.e, bench.state.serial, "first");
    run(0.05);
    PURR_CHECK(strcmp(status().room, "first") == 0);
    bench_end();
    bench_start(4, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    PURR_CHECK(status().room[0] == '\0');
    bench_end();
}

// A match the embed joins, hosted by the engine's own server: Session.Join's text is the program's to reach, nothing
// is sent before its connection is made, and then this machine plays.
static void joined(const double latency, const double jitter, const double loss)
{
    char network[] = "--network", bytes[] = "1023";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, latency, jitter, loss);
    PURR_REQUIRE(bench.e != NULL);
    said_nothing_yet();
    bench.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                          .transports = {end_transport(SERVER_END, 0u)}},
                                      carrier.now);
    PURR_REQUIRE(bench.server != NULL);
    run(0.2);
    PURR_CHECK(bench.state.supplied && bench.state.ask == PURR_EMBED_NETWORK_IDLE); // Main's match, alone
    const uint32_t alone = bench.state.serial;

    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "over-there", 0u));
    purr_embed_network_of(bench.e, &bench.state);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_JOIN && bench.state.serial != alone && !bench.state.connected);
    PURR_CHECK(strcmp(bench.state.text, "over-there") == 0);
    const uint32_t serial = bench.state.serial;
    PURR_CHECK(!purr_embed_consensus_room(bench.e, serial, "room\n\n\n", 1u, false)); // It has a host: it's no room's
    // Until the program's connection is made nothing goes out, and the session waits
    run(0.5);
    PURR_CHECK(carrier.sent == 0u && bench.batches == 0u);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTING);
    PURR_CHECK(strcmp(status().room, "over-there") == 0); // What was joined, until the program says another
    PURR_CHECK(purr_embed_network_peer(bench.e, serial, 0u, true));
    purr_embed_network_of(bench.e, &bench.state);
    PURR_CHECK(bench.state.connected);
    RUN_UNTIL(loss > 0.0 ? 10.0 : 2.0, status().state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED && !status().server);
    PURR_CHECK(said("game: here"));
    purr_embed_network_address(bench.e, serial, "host 1");
    run(0.5);
    PURR_CHECK(strcmp(status().room, "host 1") == 0);
    PURR_CHECK(bench.served_at[bench.served_last].joined == 1 && seen().weight == 3000);

    // This machine's input and its command reach the host's world
    const int before = bench.served_at[bench.served_last].held;
    hold_space(true);
    run(1.0);
    hold_space(false);
    const Bump bump = {.by = 7};
    PURR_CHECK(purr_embed_command(bench.e, purr_game_layout.type_count, 0, 0, &bump, sizeof bump));
    RUN_UNTIL(loss > 0.0 ? 6.0 : 1.0, bench.served_at[bench.served_last].bumps == 7);
    run(1.0);
    const tally host = bench.served_at[bench.served_last];
    PURR_CHECK(host.bumps == 7);
    PURR_CHECK(host.held - before >= 50 && host.held - before <= 70);

    // It plays: the host confirms its ticks, its world was never sent again, and after a quiet second what its views
    // saw of a tick is what the host's world was after that tick
    const purr_embed_status s = status();
    PURR_CHECK(s.resyncs == 0 && s.world_resends == 0u && s.verified_tick + 40u > (uint32_t)bench.served_last && s.verified_tick > 200u);
    const int tick = bench.served_last;
    PURR_REQUIRE(tick >= 0 && tick < TICKS && seen_at[tick].has);
    PURR_CHECK(seen_at[tick].joined == host.joined && seen_at[tick].left == host.left && seen_at[tick].held == host.held
               && seen_at[tick].bumps == host.bumps && seen_at[tick].weight == host.weight);

    // A network that carries nothing for longer than the host keeps ticks, and less long than a connection waits:
    // the host sends this machine the world again, which its status says as that and as no fault of its world's
    if (loss == 0.0) {
        carrier.loss = 1.0;
        run(4.5);
        carrier.loss = 0.0;
        RUN_UNTIL(5.0, status().world_resends == 1u && status().verified_tick + 40u > (uint32_t)bench.served_last);
        const purr_embed_status back = status();
        PURR_CHECK(back.state == PURR_SESSION_CONNECTED && back.world_resends == 1u && back.resyncs == 0u);
        PURR_CHECK(back.verified_tick + 40u > (uint32_t)bench.served_last);
        PURR_CHECK(back.repairs == 0u); // This game has no client projections: nothing is repaired
    }

    // Nothing longer than the embed's network carries went either way, and the world came in parts sized by it
    PURR_CHECK(carrier.over == 0u && carrier.longest[0][SERVER_END] <= 1023u);
    PURR_CHECK(carrier.longest[1][SERVER_END] <= 1023u && carrier.longest[1][SERVER_END] >= 823u);
    if (loss > 0.0) PURR_CHECK(carrier.lost > 20u && carrier.late > 20u);

    // Leaving: the goodbye is there to take at once, on the network as it was, and then nothing is asked of it; the
    // host hears it well before this machine's silence would say the same
    const uint32_t sent = carrier.sent;
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    take();
    PURR_CHECK(carrier.sent > sent);
    purr_embed_network_of(bench.e, &bench.state);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE && bench.state.serial != serial);
    RUN_UNTIL(loss > 0.0 ? 6.0 : 0.5, bench.served_at[bench.served_last].left == 1);
    PURR_CHECK(bench.served_at[bench.served_last].left == 1);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE && said("game: gone Left: \n"));
    bench_end();
}

// Godot's Session.leave sends both requests before the next frame. A status read can fall between them.
PURR_TEST(embed_network_leaving_a_guest_for_solo_forgets_the_room_immediately)
{
    char network[] = "--network", bytes[] = "1023";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    bench.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                          .transports = {end_transport(SERVER_END, 0u)}},
                                      carrier.now);
    PURR_REQUIRE(bench.server != NULL);
    PURR_REQUIRE(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "over-there", 0u));
    step();
    PURR_REQUIRE(purr_embed_network_peer(bench.e, bench.state.serial, 0u, true));
    RUN_UNTIL(2.0, status().state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(status().state == PURR_SESSION_CONNECTED && !status().server);
    PURR_REQUIRE(strcmp(status().room, "over-there") == 0);
    PURR_REQUIRE(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    PURR_CHECK(status().room[0] == '\0');
    PURR_REQUIRE(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    PURR_CHECK(status().server && !status().open && status().room[0] == '\0');
    RUN_UNTIL(2.0, status().verified_tick >= 2u);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED && status().verified_tick >= 2u);
    PURR_CHECK(status().server && !status().open && status().player && status().room[0] == '\0');
    bench_end();
}

PURR_TEST(embed_network_joins_a_match_through_the_program)
{
    joined(0.0, 0.0, 0.0);
}

PURR_TEST(embed_network_joins_a_match_on_a_network_that_drops_reorders_and_delays)
{
    joined(0.04, 0.03, 0.1);
}

static void sample_changing(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Keys *)input = (Keys){.space = tick % 2u != 0u};
}

// Another program's frames come in real time, so its matches have a clock: where running the predicted ticks again
// costs more than a frame can afford, this machine delays its input until it does, as purr_prediction says. Another
// player's input changes every tick, so every guess of it is wrong.
PURR_TEST(embed_network_a_slow_machine_delays_its_input)
{
    char network[] = "--network", bytes[] = "0";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.06, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    purr_loopback *const beside = purr_loopback_create(5u);
    bench.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                          .transports = {end_transport(SERVER_END, 0u),
                                                                         purr_loopback_endpoint(beside, 1u)}},
                                      carrier.now);
    PURR_REQUIRE(bench.server != NULL);
    purr_client *const other = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                                                                      .transport = purr_loopback_endpoint(beside, 2u),
                                                                      .server = purr_loopback_address(1u),
                                                                      .sample = sample_changing, .lead = 2}, carrier.now);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "there", 0u));
    purr_embed_network_of(bench.e, &bench.state);
    PURR_CHECK(purr_embed_network_peer(bench.e, bench.state.serial, 0u, true));
#define STEP_BOTH() (purr_loopback_set_time(beside, carrier.now), purr_client_update(other, carrier.now), step())
    for (int i = 0; i < 180; i++) STEP_BOTH();
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED && seen().joined == 2);
    PURR_CHECK(status().again_ticks > 100u); // Its guesses are wrong, and the status counts what that takes
    burn_ns = 2000000u;
    for (int i = 0; i < 600 && status().delay_ticks == 0u; i++) STEP_BOTH();
    burn_ns = 0u;
#undef STEP_BOTH
    PURR_CHECK(status().delay_ticks > 0u);
    PURR_CHECK(status().resyncs == 0u && status().world_resends == 0u);
    purr_client_destroy(other);
    purr_server_destroy(bench.server);
    bench.server = NULL;
    purr_loopback_destroy(beside);
    bench_end();
}

static void sample_turning(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Keys *)input = (Keys){.space = tick / 20u % 2u != 0u};
}

// How far off the match a second of frames draws another player who turns round every 20 ticks, at a smoothing: less
// than 0 sets none
static double drawn_off(const float smoothing)
{
    char network[] = "--network", bytes[] = "0";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.03, 0.0, 0.0);
    if (!bench.e) return -1.0;
    purr_loopback *const beside = purr_loopback_create(5u);
    bench.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                          .transports = {end_transport(SERVER_END, 0u),
                                                                         purr_loopback_endpoint(beside, 1u)}},
                                      carrier.now);
    purr_client *const other = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                                                                      .transport = purr_loopback_endpoint(beside, 2u),
                                                                      .server = purr_loopback_address(1u),
                                                                      .sample = sample_turning, .lead = 2}, carrier.now);
    purr_embed_request(bench.e, PURR_REQUEST_JOIN, "there", 0u);
    purr_embed_network_of(bench.e, &bench.state);
    purr_embed_network_peer(bench.e, bench.state.serial, 0u, true);
    if (smoothing >= 0.0f) purr_embed_correction_smoothing(bench.e, smoothing);
    for (int i = 0; i < 480; i++) {
        if (i == 240) off_match = 0.0;
        purr_loopback_set_time(beside, carrier.now);
        purr_client_update(other, carrier.now);
        step();
    }
    const bool in = status().state == PURR_SESSION_CONNECTED && seen().joined == 2;
    purr_client_destroy(other);
    purr_server_destroy(bench.server);
    bench.server = NULL;
    purr_loopback_destroy(beside);
    bench_end();
    return in ? off_match : -1.0;
}

// The program's say in how softly a wrong guess eases out
PURR_TEST(embed_network_corrections_are_as_soft_as_the_program_says)
{
    PURR_CHECK(drawn_off(0.0f) == 0.0); // Each frame at the match's place, the frame of a correction too
    const double usual = drawn_off(-1.0f); // A new match program's own: the last one's 0 went with it
    PURR_CHECK(usual > 1.0);
    PURR_CHECK(drawn_off(1.0f) == usual);
    const double soft = drawn_off(2.0f), softer = drawn_off(4.0f);
    PURR_CHECK(soft > usual * 1.2 && softer > soft * 1.1);

    char network[] = "--network", bytes[] = "0";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    purr_embed_correction_smoothing(bench.e, 3.0f);
    run(0.05);
    PURR_CHECK(!said("correction smoothing"));
    purr_embed_correction_smoothing(bench.e, -1.0f);
    run(0.05);
    PURR_CHECK(said("correction smoothing can't be -1, so it stays 3"));
    bench_end();
}

// Each match has a seed of its own, from the system, unless the command line says which
PURR_TEST(embed_network_each_match_has_a_seed_of_its_own)
{
    int seeds[2];
    for (int i = 0; i < 2; i++) {
        bench_start(1, (char *[]){program}, 0.0, 0.0, 0.0);
        PURR_REQUIRE(bench.e != NULL);
        run(0.1);
        seeds[i] = seeded;
        bench_end();
    }
    PURR_CHECK(seeds[0] != seeds[1]); // (Alike once in two thousand million)
    char seed[] = "--seed", seven[] = "7";
    bench_start(3, (char *[]){program, seed, seven}, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(0.1);
    PURR_CHECK(seeded == 7);
    bench_end();
}

// What goes wrong on the program's network reaches the game as its session's own reason, with the program's words.
PURR_TEST(embed_network_failures_reach_the_game_in_words)
{
    char network[] = "--network", bytes[] = "0";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    said_nothing_yet();
    run(0.1);

    // An address nobody answers at: the program says so before any connection
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "nowhere", 0u));
    run(0.2);
    uint32_t serial = bench.state.serial;
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_JOIN);
    PURR_CHECK(purr_embed_network_failed(bench.e, serial, PURR_DISCONNECT_FAILED, "Nobody answers at nowhere: check the address."));
    run(0.1);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE);
    PURR_CHECK(said("game: gone Failed: Nobody answers at nowhere: check the address.\n"));
    // ...and the status says the same for the program's own code to read, frames after the game heard it
    PURR_CHECK(status().reason == PURR_DISCONNECT_FAILED);
    PURR_CHECK(strcmp(status().message, "Nobody answers at nowhere: check the address.") == 0);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE && bench.state.serial != serial);
    // What comes late, of a network that's stopped, is nothing's: no failure, no connection, no datagram, no address
    const uint8_t late[12] = {0, 0, 0, 0, 4, 0, 0, 0, 1, 2, 3, 4};
    PURR_CHECK(!purr_embed_network_failed(bench.e, serial, PURR_DISCONNECT_FULL, "late"));
    PURR_CHECK(!purr_embed_network_failed(bench.e, bench.state.serial, PURR_DISCONNECT_FULL, "idle"));
    PURR_CHECK(!purr_embed_network_peer(bench.e, serial, 0u, true));
    PURR_CHECK(purr_embed_network_in(bench.e, serial, late, sizeof late) == 0u);
    PURR_CHECK(purr_embed_network_in(bench.e, bench.state.serial, late, sizeof late) == 0u);
    purr_embed_network_address(bench.e, serial, "late");
    run(0.1);
    PURR_CHECK(!said("gone Full") && status().room[0] == '\0');

    // A host that turns the connection away
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "full-house", 0u));
    run(0.1);
    const uint32_t stale = serial;
    serial = bench.state.serial;
    // What comes late of the network before, while another is asked for, is still nothing's: this one goes on
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_JOIN && serial != stale);
    PURR_CHECK(!purr_embed_network_failed(bench.e, stale, PURR_DISCONNECT_BANNED, "stale"));
    PURR_CHECK(!purr_embed_network_peer(bench.e, stale, 0u, false));
    PURR_CHECK(purr_embed_network_in(bench.e, stale, late, sizeof late) == 0u);
    purr_embed_network_address(bench.e, stale, "stale");
    run(0.1);
    PURR_CHECK(bench.state.serial == serial && bench.state.ask == PURR_EMBED_NETWORK_JOIN);
    PURR_CHECK(!said("gone Banned") && !said("gone TimedOut") && strcmp(status().room, "full-house") == 0);
    PURR_CHECK(purr_embed_network_in(bench.e, serial, late, sizeof late) == 1u); // This one's is taken
    PURR_CHECK(purr_embed_network_failed(bench.e, serial, PURR_DISCONNECT_FULL, "The host is full."));
    run(0.1);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE && said("game: gone Full: The host is full.\n"));
    PURR_CHECK(status().reason == PURR_DISCONNECT_FULL && strcmp(status().message, "The host is full.") == 0);

    // A reason that's none is Failed, and no words are none
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "odd", 0u));
    run(0.1);
    // (Joining again, the status has nothing of the match before)
    PURR_CHECK(status().state == PURR_SESSION_CONNECTING && status().reason == PURR_DISCONNECT_LEFT && status().message[0] == '\0');
    PURR_CHECK(!said("game: gone Failed: \n"));
    PURR_CHECK(purr_embed_network_failed(bench.e, bench.state.serial, 99u, NULL));
    run(0.1);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE && said("game: gone Failed: \n"));

    // A match this machine plays in whose connection is lost, by a network that says no more than that
    bench.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                          .transports = {end_transport(SERVER_END, 0u)}},
                                      carrier.now);
    PURR_REQUIRE(bench.server != NULL);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "over-there", 0u));
    run(0.05);
    serial = bench.state.serial;
    PURR_CHECK(purr_embed_network_peer(bench.e, serial, 0u, true));
    RUN_UNTIL(2.0, status().state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_embed_network_peer(bench.e, serial, 0u, false));
    run(0.1);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE);
    PURR_CHECK(said("game: gone TimedOut: The connection to the match's host was lost.\n"));
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    purr_server_destroy(bench.server);
    bench.server = NULL;

    // A host whose network can't take players where it said (a port that's taken): the match ends, saying so, and
    // the next one opens on the network again
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    run(0.1);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 9000u));
    run(0.1);
    serial = bench.state.serial;
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.port == 9000u && status().open);
    PURR_CHECK(purr_embed_network_failed(bench.e, serial, PURR_DISCONNECT_FAILED,
                                         "Port 9000 is taken on this machine: close what has it, or open on another."));
    run(0.1);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE);
    PURR_CHECK(said("game: gone Failed: Port 9000 is taken on this machine: close what has it, or open on another.\n"));
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 9001u));
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.port == 9001u && bench.state.serial != serial);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED && status().open);
    bench_end();
}

// A goodbye that arrives just before its connection closes (a kick's, as a transport that has connections closes the
// kicked player's): the frame reads it first, so the game hears the reason the host gave, and the connection's end,
// said after that frame as purr/embed.h has it, is of a network that's over and is nothing.
PURR_TEST(embed_network_a_goodbye_is_heard_before_its_connections_end)
{
    char network[] = "--network", bytes[] = "0";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    said_nothing_yet();
    bench.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                          .transports = {end_transport(SERVER_END, 0u)}},
                                      carrier.now);
    PURR_REQUIRE(bench.server != NULL);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "over-there", 0u));
    run(0.05);
    const uint32_t serial = bench.state.serial;
    PURR_CHECK(purr_embed_network_peer(bench.e, serial, 0u, true));
    RUN_UNTIL(2.0, status().state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(status().state == PURR_SESSION_CONNECTED);
    run(0.2);

    PURR_REQUIRE(purr_server_kick(bench.server, (purr_player_id){status().player}, "Out you go."));
    // The frames that carry the goodbye over, and the one that reads it; the program learns of the closed
    // connection with it, and says so after that frame
    RUN_UNTIL(1.0, status().state == PURR_SESSION_OFFLINE);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE);
    PURR_CHECK(!purr_embed_network_peer(bench.e, serial, 0u, false));
    PURR_CHECK(!purr_embed_network_failed(bench.e, serial, PURR_DISCONNECT_SERVER_LEFT, "The host closed the connection."));
    run(0.2);
    PURR_CHECK(said("game: gone Kicked: Out you go.\n"));
    PURR_CHECK(status().reason == PURR_DISCONNECT_KICKED && strcmp(status().message, "Out you go.") == 0);
    PURR_CHECK(!said("gone TimedOut") && !said("gone ServerLeft"));
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE && bench.state.serial != serial);
    bench_end();
}

// A host's kick, ban and unban of one player, asked by the other program as its plain code's Session.Kick asks
// (purr_embed_request with the player's id as its number): the player hears why, a banned one is kept out with the
// ban's message, and comes back as the same player once the ban is lifted. No player is nobody, and nothing is
// asked of the match for it.
PURR_TEST(embed_network_kicks_bans_and_unbans_a_player_by_its_id)
{
    char network[] = "--network", bytes[] = "0", host[] = "--host";
    char *argv[] = {program, network, bytes, host};
    bench_start(4, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(0.1);
    PURR_REQUIRE(status().server && status().open);
    join_as(1u, 0u);
    RUN_UNTIL(3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    uint32_t player = purr_client_status_of(bench.clients[1]).player.id;
    PURR_CHECK(player != 0u && player != status().player);

    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_KICK, "Nobody.", 0u));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_BAN, "Nobody.", 0u));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_UNBAN, NULL, 0u));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_KICK, "Nobody.", PURR_PLAYERS_MOST + 1u));
    run(0.3);
    PURR_CHECK(purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);

    // Kicked: it hears the message, and may come back
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_KICK, "Out you go.", player));
    RUN_UNTIL(2.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_OFFLINE);
    purr_client_status gone = purr_client_status_of(bench.clients[1]);
    PURR_CHECK(gone.state == PURR_SESSION_OFFLINE && gone.reason == PURR_DISCONNECT_KICKED);
    PURR_CHECK(strcmp(gone.message, "Out you go.") == 0);
    purr_client_destroy(bench.clients[1]);
    bench.clients[1] = NULL;
    join_as(1u, 0u);
    RUN_UNTIL(3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    player = purr_client_status_of(bench.clients[1]).player.id;
    const uint64_t cookie = purr_client_status_of(bench.clients[1]).cookie;
    PURR_CHECK(player != 0u && cookie != 0u);
    // (What it comes back with, to be the same player: the cookie its last connection was given)
    const purr_client_desc again = {.game = &purr_game_api, .transport = end_transport(1u, 0u), .server = embed_at,
                                    .sample = sample, .user = &bench.held[1], .lead = 2, .cookie = cookie};

    // Banned: sent away with the message, and refused with it when it comes back
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_BAN, "Cheating.", player));
    RUN_UNTIL(2.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_OFFLINE);
    gone = purr_client_status_of(bench.clients[1]);
    PURR_CHECK(gone.state == PURR_SESSION_OFFLINE && gone.reason == PURR_DISCONNECT_BANNED);
    PURR_CHECK(strcmp(gone.message, "Cheating.") == 0);
    purr_client_destroy(bench.clients[1]);
    bench.clients[1] = purr_client_create(&again, carrier.now);
    RUN_UNTIL(3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_OFFLINE);
    gone = purr_client_status_of(bench.clients[1]);
    PURR_CHECK(gone.state == PURR_SESSION_OFFLINE && gone.reason == PURR_DISCONNECT_BANNED);
    PURR_CHECK(strcmp(gone.message, "Cheating.") == 0);

    // Unbanned: in again, as the same player
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_UNBAN, NULL, player));
    purr_client_destroy(bench.clients[1]);
    bench.clients[1] = purr_client_create(&again, carrier.now);
    RUN_UNTIL(3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(bench.clients[1]).player.id == player);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED && status().server && status().open); // The match went on
    bench_end();
}

// A network that carries less than a match needs opens and joins nothing, and the program is told what to do; one
// that says nothing is supplied leaves Purr's own in place, and saying so at run time is for the next match.
PURR_TEST(embed_network_under_the_least_and_none)
{
    char network[] = "--network", small[] = "500", words[] = "lots";
    char *argv[] = {program, network, small};
    bench_start(3, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    said_nothing_yet();
    run(0.1);
    PURR_CHECK(bench.state.supplied && bench.state.datagram == 500u);
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 9000u));
    PURR_CHECK(strcmp(purr_embed_refused(bench.e), "Session.Open: the game's own network couldn't open the match, so it stays closed. "
                                                   "The error before this one says why. If there's none, check that the "
                                                   "network is set up and running.") == 0);
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE && !status().open);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED); // The match goes on, alone
    PURR_CHECK(said("problem: purr: this program's network carries datagrams of at most 500 bytes, but a match needs 800"));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "anywhere", 0u));
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE && said("game: gone Failed: \n"));
    // Said again at run time, with what it really carries: the next match opens on it
    purr_embed_network_supply(bench.e, true, 800u);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 9000u));
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.datagram == 800u && status().open);
    // ...and no longer supplied, the match that's on it stays on it
    purr_embed_network_supply(bench.e, false, 0u);
    run(0.1);
    PURR_CHECK(!bench.state.supplied && bench.state.ask == PURR_EMBED_NETWORK_HOST && status().open);
    bench_end();

    // A size that's no number is left out, saying so: nothing is supplied, and nothing is asked
    char *bad[] = {program, network, words};
    bench_start(3, bad, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(0.1);
    PURR_CHECK(!bench.state.supplied && bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    PURR_CHECK(said("problem: purr: --network ignored; it takes the network's largest datagram"));
    PURR_CHECK(purr_embed_network_out(bench.e, NULL) == NULL);
    bench_end();
}

// A batch handed in is read as far as its records are whole, and a datagram no session takes is dropped: nothing a
// program hands in reads or writes past it.
PURR_TEST(embed_network_takes_a_batch_as_far_as_it_is_whole)
{
    char network[] = "--network", bytes[] = "0", host[] = "--host";
    char *argv[] = {program, network, bytes, host};
    bench_start(4, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    step();
    const uint32_t serial = bench.state.serial;
    static uint8_t batch[8192];
    memset(batch, 0xAB, sizeof batch);
    uint32_t size = 0;
    const uint32_t sizes[] = {5u, 0u, 1500u, 12u};
    for (uint32_t i = 0; i < 4; i++) {
        const uint32_t head[2] = {7u, sizes[i]};
        memcpy(batch + size, head, sizeof head);
        size += 8u + ((sizes[i] + 3u) & ~3u);
    }
    PURR_CHECK(purr_embed_network_in(bench.e, serial, batch, size) == 4u);
    PURR_CHECK(purr_embed_network_in(bench.e, serial, batch, size - 1u) == 3u); // The last one's bytes aren't all there
    PURR_CHECK(purr_embed_network_in(bench.e, serial, batch, 8u + 8u + 3u) == 1u); // ...nor the second's head
    PURR_CHECK(purr_embed_network_in(bench.e, serial, batch, 7u) == 0u);
    PURR_CHECK(purr_embed_network_in(bench.e, serial, batch, 0u) == 0u);
    PURR_CHECK(purr_embed_network_in(bench.e, serial, NULL, 64u) == 0u);
    const uint32_t huge[2] = {7u, 0xFFFFFFF0u}; // A size past the batch, whose padding would wrap
    memcpy(batch, huge, sizeof huge);
    PURR_CHECK(purr_embed_network_in(bench.e, serial, batch, size) == 0u);
    // A last record whose bytes are there and whose padding isn't is not whole: nothing is read past the batch (in
    // memory of exactly its size, so that a read past it is one the sanitizer sees)
    uint8_t *unpadded = malloc(8u + 5u);
    PURR_REQUIRE(unpadded != NULL);
    const uint32_t five[2] = {7u, 5u};
    memcpy(unpadded, five, sizeof five);
    memset(unpadded + 8u, 0xAB, 5u);
    PURR_CHECK(purr_embed_network_in(bench.e, serial, unpadded, 8u + 5u) == 0u);
    free(unpadded);
    // The match reads all of it, takes none of it for a player's, and goes on
    run(0.5);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED && seen().joined == 1 && seen().left == 0);
    bench_end();
}

// Joined by the same text again, this machine is the same player to the host, as on any network: the host's address
// is a number of the text. By another text it's someone new, though one host is behind both here.
PURR_TEST(embed_network_comes_back_as_the_same_player_by_the_same_text)
{
    char network[] = "--network", bytes[] = "0";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    bench.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                          .transports = {end_transport(SERVER_END, 0u)}},
                                      carrier.now);
    PURR_REQUIRE(bench.server != NULL);
    const char *texts[] = {"over-there", "over-there", "elsewhere"};
    uint32_t players[3] = {0};
    for (uint32_t i = 0; i < 3; i++) {
        PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, texts[i], 0u));
        run(0.05);
        PURR_CHECK(purr_embed_network_peer(bench.e, bench.state.serial, 0u, true));
        RUN_UNTIL(2.0, status().state == PURR_SESSION_CONNECTED);
        PURR_CHECK(status().state == PURR_SESSION_CONNECTED);
        players[i] = status().player;
        PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
        take();
        run(0.3);
    }
    PURR_CHECK(players[0] != 0u && players[1] == players[0] && players[2] != players[0]);
    bench_end();
}

// A player of another build of the game, refused by the match the embed hosts: the player is told which part differs
// (net_test.c has the sentences), and the host, which knows nothing of the joiner's build, says once in the other
// program's log that it refused one, however many HELLOs the joiner sent
// A frame that took over 5 seconds in a match with others is said, once, with what to do: its machine stood still, and
// the timeout that can follow would otherwise blame the network or the host. A match played alone has nobody to miss
PURR_TEST(embed_network_a_machine_that_stood_still_in_a_match_with_others_is_told)
{
    char network[] = "--network", bytes[] = "1023", host[] = "--host";
    char *argv[] = {program, network, bytes, host};
    bench_start(4, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(0.1);
    said_nothing_yet();
    purr_embed_frame(bench.e, 7.0f, &bench.input, 800.0f, 600.0f);
    PURR_CHECK(!said("stood still")); // Nobody joined yet
    join_as(1u, 0u);
    RUN_UNTIL(3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    run(0.2);
    purr_embed_frame(bench.e, 2.0f, &bench.input, 800.0f, 600.0f);
    PURR_CHECK(!said("stood still")); // A hitch nobody is dropped for
    purr_embed_frame(bench.e, 7.0f, &bench.input, 800.0f, 600.0f);
    run(0.2);
    PURR_CHECK(said("notice: purr: this machine stood still for 7.0 seconds during the match"));
    PURR_CHECK(said("a machine silent for 5 seconds is dropped. Load levels, models and shaders before"));
    const char *line = strstr(heard, "stood still");
    PURR_CHECK(line && !strstr(line + 1, "stood still"));
    bench_end();
}

// Seconds until the match the embed hosts has lost a player that stopped without a word, 0 for not in `most`
static void silent_player_goes(int argc, char **argv, const double most, const uint32_t then, double *took)
{
    *took = -1.0;
    bench_start(argc, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    join_as(1u, 0u);
    RUN_UNTIL(3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    run(0.2);
    purr_client *silent = bench.clients[1];
    bench.clients[1] = NULL;
    const double from = carrier.now;
    if (then) purr_embed_timeout(bench.e, then); // In the match that runs
    const int left = seen_at[seen_last].left;
    RUN_UNTIL(most, seen_at[seen_last].left > left);
    *took = seen_at[seen_last].left > left ? carrier.now - from : 0.0;
    if (*took == 0.0) { // Still in it: the network says it's gone
        PURR_CHECK(purr_embed_network_peer(bench.e, bench.state.serial, 1u, false));
        run(0.2);
        PURR_CHECK(seen_at[seen_last].left > left);
    }
    bench.clients[1] = silent;
    bench_end();
}

PURR_TEST(embed_network_waits_for_a_silent_player_as_long_as_its_program_says)
{
    char network[] = "--network", bytes[] = "1023", host[] = "--host", timeout[] = "--timeout", three[] = "3", one[] = "1",
         says_lost[] = "--says-lost";
    double took;
    silent_player_goes(4, (char *[]){program, network, bytes, host}, 8.0, 0u, &took);
    PURR_CHECK(took > 4.8 && took < 5.4);
    silent_player_goes(6, (char *[]){program, network, bytes, host, timeout, three}, 8.0, 0u, &took);
    PURR_CHECK(took > 2.8 && took < 3.4);
    silent_player_goes(4, (char *[]){program, network, bytes, host}, 8.0, 7u, &took);
    PURR_CHECK(took > 6.8 && took < 7.4);
    // On a network that says who it lost, silence says nothing
    silent_player_goes(7, (char *[]){program, network, bytes, says_lost, host, timeout, three}, 20.0, 0u, &took);
    PURR_CHECK(took == 0.0);
    said_nothing_yet();
    bench_start(6, (char *[]){program, network, bytes, host, timeout, one}, 0.0, 0.0, 0.0);
    run(0.1);
    PURR_CHECK(said("--timeout ignored; it takes a whole number of seconds from 2 to 3600, not '1'"));
    bench_end();
}

PURR_TEST(embed_network_a_host_says_once_that_it_refused_a_join_of_another_build)
{
    char network[] = "--network", bytes[] = "1023", host[] = "--host";
    char *argv[] = {program, network, bytes, host};
    bench_start(4, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(0.1);
    PURR_CHECK(status().server && status().open);
    said_nothing_yet();
    static purr_game other;
    static uint8_t other_simulation[32];
    other = purr_game_api;
    memcpy(other_simulation, purr_game_api.simulation, 32);
    other_simulation[0] ^= 1u;
    other.simulation = other_simulation;
    bench.clients[1] = purr_client_create(&(purr_client_desc){.game = &other, .transport = end_transport(1u, 0u),
                                                                .server = embed_at},
                                          carrier.now);
    RUN_UNTIL(1.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_OFFLINE);
    const purr_client_status s = purr_client_status_of(bench.clients[1]);
    PURR_CHECK(s.state == PURR_SESSION_OFFLINE && s.reason == PURR_DISCONNECT_WRONG_BUILD);
    PURR_CHECK(strstr(s.message, "Different simulation") == s.message);
    run(0.5);
    // A notice, not a problem: the joiner's build is no fault of the host's, and an error can pause Unity's editor
    PURR_CHECK(said("notice: purr: a join was refused: the joiner's build of the game is not this one\n"));
    const char *line = strstr(heard, "a join was refused");
    PURR_CHECK(line && !strstr(line + 1, "a join was refused"));
    PURR_CHECK(status().server && status().open && status().state == PURR_SESSION_CONNECTED); // The match goes on
    bench_end();
}

static bool edits_say(const char *want)
{
    const char *line = purr_embed_edits_next(bench.e);
    return want ? line && strcmp(line, want) == 0 : line == NULL;
}

// The edits of a match in every tool of it (purr_embed_edits_next), as a program run by a tool has
// them, a line at a time: it's told of the match once others can come, then nothing while it's alone, the running
// simulation once another is in, an edit taken to offer then alone, and the match let go as the other leaves. One with
// no tool yet does nothing with what a tool says.
PURR_TEST(embed_shares_the_hosts_edits_while_another_is_in_the_match)
{
    char network[] = "--network", bytes[] = "0", host[] = "--host";
    char *argv[] = {program, network, bytes, host};
    bench_start(4, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(0.1);
    char offer[256], changed[65], hold[128] = "hold\t";
    memset(changed, 'a', 64);
    changed[64] = '\0';
    snprintf(offer, sizeof offer, "say\toffer\t%s\t%s\tYnl0ZXM=", changed, changed);
    PURR_CHECK(edits_say("begin") && edits_say(NULL));
    PURR_CHECK(purr_embed_edits_take(bench.e, offer) && edits_say(NULL));
    PURR_CHECK(purr_embed_edits_take(bench.e, "share\tthis tool\t0"));
    run(0.3);
    PURR_CHECK(edits_say(NULL));
    PURR_CHECK(purr_embed_edits_take(bench.e, offer) && edits_say("said\t0")); // Alone, its builds go in by themselves

    join_as(1u, 0u);
    RUN_UNTIL(3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    run(0.1);
    const uint8_t *simulation = purr_game_simulation(&purr_game_api);
    for (uint32_t i = 0; i < 32u; i++) snprintf(hold + 5u + 2u * i, 3, "%02x", simulation[i]);
    snprintf(offer, sizeof offer, "say\toffer\t%s\t%s\tYnl0ZXM=", changed, hold + 5);
    strcat(hold, "\thost");
    PURR_CHECK(edits_say(hold) && edits_say(NULL));
    enum { FRAMES = 200000 };
    const uint64_t began = purr_time_now_ns();
    uint32_t told = 0;
    for (uint32_t i = 0; i < FRAMES; i++) told += purr_embed_edits_next(bench.e) != NULL;
    printf("     edits: %.0f ns a frame with nothing to tell\n", (double)(purr_time_now_ns() - began) / FRAMES);
    PURR_CHECK(told == 0u);
    PURR_CHECK(!purr_embed_edits_take(bench.e, "say\toffer\tabc")); // Without its identity
    PURR_CHECK(!purr_embed_edits_take(bench.e, "warn\tSomething to show")); // The program's own to do
    PURR_CHECK(edits_say(NULL));
    char other[256];
    snprintf(other, sizeof other, "say\toffer\t%s\t%s\tYnl0ZXM=", changed, changed);
    PURR_CHECK(purr_embed_edits_take(bench.e, other) && edits_say("said\t0")); // A change of a build that doesn't run
    PURR_CHECK(purr_embed_edits_take(bench.e, offer) && edits_say("said\t1"));
    run(0.2);
    PURR_CHECK(edits_say(NULL)); // A player no tool runs has some seconds to say otherwise

    purr_client_destroy(bench.clients[1]);
    bench.clients[1] = NULL;
    const char *line = NULL;
    RUN_UNTIL(20.0, (line = purr_embed_edits_next(bench.e)) != NULL && strcmp(line, "release") == 0);
    PURR_CHECK(line && strcmp(line, "release") == 0);
    PURR_CHECK(purr_embed_edits_take(bench.e, offer) && edits_say("said\t0"));
    bench_end();
}

// The program's own check of who joins (purr_embed_authenticates): the match the embed hosts takes a player whose
// proof it said is good, as the account it named, and another reads its words; a player of a program that has made no
// proof yet waits
PURR_TEST(embed_network_checks_who_joins_the_match_it_hosts)
{
    char network[] = "--network", bytes[] = "1023", host[] = "--host";
    char *argv[] = {program, network, bytes, host};
    bench_start(4, argv, 0.02, 0.01, 0.1);
    PURR_REQUIRE(bench.e != NULL);
    purr_embed_authenticates(bench.e, PURR_EMBED_WHO_CHECKED);
    run(0.1);
    purr_embed_check check;
    PURR_REQUIRE(status().server && !status().open && status().state == PURR_SESSION_CONNECTED);
    const uint32_t host_player = status().player;
    PURR_REQUIRE(purr_embed_proof_wanted(bench.e));
    purr_embed_prove(bench.e, (const uint8_t *)"bad", 3);
    PURR_REQUIRE(purr_embed_check_next(bench.e, &check));
    PURR_CHECK(check.size == 3 && !memcmp(check.proof, "bad", 3));
    PURR_CHECK(purr_embed_check_answer(bench.e, check.id, NULL, 0, "Host refused."));
    run(0.1);
    PURR_CHECK(!status().open && status().player == host_player && status().state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status().reason == PURR_DISCONNECT_DENIED && !strcmp(status().message, "Host refused."));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 0));
    run(0.1);
    PURR_REQUIRE(purr_embed_proof_wanted(bench.e));
    purr_embed_prove(bench.e, (const uint8_t *)"host", 4);
    PURR_REQUIRE(purr_embed_check_next(bench.e, &check));
    const uint64_t cancelled = check.id;
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_CLOSE, NULL, 0));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 0));
    run(0.1);
    PURR_REQUIRE(purr_embed_proof_wanted(bench.e));
    purr_embed_prove(bench.e, (const uint8_t *)"host", 4);
    PURR_REQUIRE(purr_embed_check_next(bench.e, &check));
    PURR_CHECK(!purr_embed_check_answer(bench.e, cancelled, (const uint8_t *)"old", 3, NULL));
    PURR_REQUIRE(!status().open && purr_embed_check_answer(bench.e, check.id, (const uint8_t *)"host", 4, NULL));
    run(0.1);
    PURR_REQUIRE(status().open && status().player == host_player);
    PURR_CHECK(!purr_embed_proof_wanted(bench.e) && !purr_embed_check_next(bench.e, &check));
    const char *proofs[ENDS] = {NULL, "good", "bad"};
    purr_gate *gates[ENDS] = {NULL};
    for (uint32_t end = 1; end <= 2; end++) {
        gates[end] = purr_gate_create(end_transport(end, 0u), false, embed_at, carrier.now);
        PURR_REQUIRE(gates[end] != NULL);
        bench.clients[end] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_gate_transport(gates[end]),
                                                                    .server = embed_at, .lead = 2}, carrier.now);
    }
    uint32_t checked = 0;
    for (const double until = carrier.now + 6.0; carrier.now < until;) {
        for (uint32_t end = 1; end <= 2; end++) {
            purr_gate_update(gates[end], carrier.now);
            if (purr_gate_asked(gates[end]))
                PURR_CHECK(purr_gate_prove(gates[end], (const uint8_t *)proofs[end], (uint32_t)strlen(proofs[end])));
        }
        step();
        while (purr_embed_check_next(bench.e, &check)) {
            checked++;
            PURR_CHECK(check.size == strlen(proofs[check.peer]) && memcmp(check.proof, proofs[check.peer], check.size) == 0);
            if (check.peer == 1u) PURR_CHECK(purr_embed_check_answer(bench.e, check.id, (const uint8_t *)"7656", 4u, NULL));
            else PURR_CHECK(purr_embed_check_answer(bench.e, check.id, NULL, 0u, "Buy the game first."));
            PURR_CHECK(!purr_embed_check_answer(bench.e, check.id, NULL, 0u, ""));
        }
    }
    PURR_CHECK(checked == 2u);
    PURR_CHECK(purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(bench.clients[2]).state != PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_gate_denied(gates[2]) && strcmp(purr_gate_denied(gates[2]), "Buy the game first.") == 0);
    PURR_CHECK(seen().joined == 2);
    bench_end();
    for (uint32_t end = 1; end <= 2; end++) purr_gate_destroy(gates[end]);
}

// A network that finds out who its peers are before it names them (PURR_EMBED_WHO_NETWORK, PurrNet's connection): nobody
// is asked again, and a peer's number is its player, who has its place back as it joins again, as a game started anew
// does, with no cookie of the match. Where the network doesn't, such a one is someone new
PURR_TEST(embed_network_knows_a_player_by_the_number_its_network_gave_it)
{
    for (uint32_t knows = 0; knows < 2; knows++) {
        char network[] = "--network", bytes[] = "1023", host[] = "--host";
        char *argv[] = {program, network, bytes, host};
        bench_start(4, argv, 0.02, 0.0, 0.0);
        PURR_REQUIRE(bench.e != NULL);
        purr_embed_authenticates(bench.e, knows ? PURR_EMBED_WHO_NETWORK : PURR_EMBED_WHO_ANYONE);
        run(0.1);
        uint32_t first = 0;
        for (uint32_t time = 0; time < 2; time++) {
            PURR_CHECK(purr_embed_network_peer(bench.e, bench.state.serial, 1u, true));
            join_as(1u, 0u);
            RUN_UNTIL(3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
            const purr_client_status s = purr_client_status_of(bench.clients[1]);
            PURR_REQUIRE(s.state == PURR_SESSION_CONNECTED);
            if (time == 0u) {
                first = s.player.id;
                join_as(2u, 0u); // Another peer is another player, whoever else is in the match
                RUN_UNTIL(3.0, purr_client_status_of(bench.clients[2]).state == PURR_SESSION_CONNECTED);
                PURR_CHECK(purr_client_status_of(bench.clients[2]).player.id != first);
            } else PURR_CHECK((s.player.id == first) == (knows == 1u));
            run(0.2);
            purr_client_destroy(bench.clients[1]);
            bench.clients[1] = NULL;
            run(0.3);
            (void)purr_embed_network_peer(bench.e, bench.state.serial, 1u, false);
            run(0.3);
            PURR_CHECK(seen().left == (int)time + 1);
        }
        purr_embed_check check;
        PURR_CHECK(!purr_embed_check_next(bench.e, &check) && !purr_embed_proof_wanted(bench.e));
        bench_end();
    }
}

// ...and the other half: the embed joins a match whose host asks who its players are. What its program proves is what
// the host checks, the words it's denied with are the game's Disconnected's, and so are the program's own where it
// can't prove anything; a program with no authenticator says that
PURR_TEST(embed_network_proves_who_its_player_is)
{
    char network[] = "--network", bytes[] = "1023";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.02, 0.01, 0.1);
    PURR_REQUIRE(bench.e != NULL);
    purr_gate *gate = purr_gate_create(end_transport(SERVER_END, 0u), true, (purr_address){0}, carrier.now);
    PURR_REQUIRE(gate != NULL);
    bench.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                          .transports = {purr_gate_transport(gate)},
                                                          .identity_user = gate, .identity = purr_gate_identity},
                                      carrier.now);
    PURR_REQUIRE(bench.server != NULL);
    const char *ends[] = {"", "game: gone Denied: Buy the game first.\n", "game: gone Denied: Steam isn't running.\n",
                          "game: gone Denied: The server checks its players, but this build of the game has no authenticator"};
    for (uint32_t i = 0; i < 4; i++) {
        said_nothing_yet();
        purr_embed_authenticates(bench.e, i < 3 ? PURR_EMBED_WHO_CHECKED : PURR_EMBED_WHO_ANYONE);
        PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "over-there", 0u));
        run(0.05);
        PURR_CHECK(purr_embed_network_peer(bench.e, bench.state.serial, 0u, true));
        uint32_t wanted = 0;
        for (const double until = carrier.now + 5.0; carrier.now < until && status().state == (i ? PURR_SESSION_CONNECTING : status().state);) {
            purr_gate_update(gate, carrier.now);
            for (purr_gate_check check; purr_gate_next(gate, &check);) {
                PURR_CHECK(check.size == 8u && memcmp(check.proof, "ticket ", 7) == 0);
                if (check.proof[7] == '0') PURR_CHECK(purr_gate_answer(gate, check.id, "anna", 4u, NULL));
                else PURR_CHECK(purr_gate_answer(gate, check.id, NULL, 0u, "Buy the game first."));
            }
            step();
            if (!purr_embed_proof_wanted(bench.e)) continue;
            wanted++;
            const char ticket[] = {'t', 'i', 'c', 'k', 'e', 't', ' ', (char)('0' + i)};
            if (i == 2u) purr_embed_prove_failed(bench.e, "Steam isn't running.");
            else purr_embed_prove(bench.e, (const uint8_t *)ticket, sizeof ticket);
        }
        PURR_CHECK(wanted == (i < 3u ? 1u : 0u));
        if (i == 0u) {
            PURR_CHECK(status().state == PURR_SESSION_CONNECTED);
            PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
            take();
            run(0.3);
            continue;
        }
        run(0.1);
        PURR_CHECK(status().state == PURR_SESSION_OFFLINE && said(ends[i]));
        PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    }
    bench_end();
    purr_gate_destroy(gate);
}

static bool refused_with(const char *part)
{
    return strstr(purr_embed_refused(bench.e), part) != NULL;
}

// A command, asked of a machine in no match, isn't sent, and says why; nor on its way into one. In the match it is
PURR_TEST(embed_network_a_command_in_no_match_is_refused_in_words)
{
    char network[] = "--network", bytes[] = "1023";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(0.1);
    const Bump bump = {.by = 7};
    const uint32_t type = purr_game_layout.type_count;
    PURR_CHECK(purr_embed_command(bench.e, type, 0, 0, &bump, sizeof bump) && purr_embed_refused(bench.e)[0] == '\0');
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    PURR_CHECK(!purr_embed_command(bench.e, type, 0, 0, &bump, sizeof bump)); // At once, before a frame
    PURR_CHECK(strcmp(purr_embed_refused(bench.e), "this machine is in no match. Send commands once it has started or joined one.") == 0);
    step();
    PURR_CHECK(!purr_embed_command(bench.e, type, 0, 0, &bump, sizeof bump) && refused_with("in no match"));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "over-there", 0u) && purr_embed_refused(bench.e)[0] == '\0');
    step();
    PURR_REQUIRE(status().state == PURR_SESSION_CONNECTING);
    PURR_CHECK(!purr_embed_command(bench.e, type, 0, 0, &bump, sizeof bump) && refused_with("isn't in the match yet"));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    run(0.1);
    const int before = seen().bumps;
    PURR_CHECK(!purr_embed_command(bench.e, type, 0, 0, &bump, sizeof bump - 1u) && refused_with("Build it again."));
    PURR_CHECK(!purr_embed_command(bench.e, type + 90u, 0, 0, &bump, sizeof bump) && refused_with("no such command"));
    PURR_CHECK(purr_embed_command(bench.e, type, 0, 0, &bump, sizeof bump));
    run(0.1);
    PURR_CHECK(seen().bumps == before + 7);
    bench_end();
}

// What only the machine that runs a match can do, asked on one that joined it: refused in the words of the game's own
// language, and nothing comes of it. Its own code's Session.Kick says the same where its messages go, once
PURR_TEST(embed_network_a_guest_is_told_what_only_the_host_can_do)
{
    char network[] = "--network", bytes[] = "1023";
    char *argv[] = {program, network, bytes};
    bench_start(3, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    bench.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                          .transports = {end_transport(SERVER_END, 0u)}}, carrier.now);
    PURR_REQUIRE(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "over-there", 0u));
    step();
    PURR_REQUIRE(purr_embed_network_peer(bench.e, bench.state.serial, 0u, true));
    RUN_UNTIL(2.0, status().state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(status().state == PURR_SESSION_CONNECTED && !status().server);
    static const struct {
        purr_session_request_kind kind;
        const char *call;
    } only_hosts[] = {{PURR_REQUEST_KICK, "Session.Kick: "}, {PURR_REQUEST_KICK_ALL, "Session.KickAll: "},
                      {PURR_REQUEST_BAN, "Session.Ban: "},   {PURR_REQUEST_UNBAN, "Session.Unban: "},
                      {PURR_REQUEST_END, "Session.End: "},   {PURR_REQUEST_CLOSE, "Session.Close: "}};
    for (size_t i = 0; i < sizeof only_hosts / sizeof only_hosts[0]; i++) {
        PURR_CHECK(!purr_embed_request(bench.e, only_hosts[i].kind, "out", 1u));
        PURR_CHECK(strncmp(purr_embed_refused(bench.e), only_hosts[i].call, strlen(only_hosts[i].call)) == 0);
        PURR_CHECK(refused_with("another machine runs this match, so this does nothing."));
    }
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, PURR_PORT_UNSAID));
    PURR_CHECK(refused_with("Session.Open: this machine is in a match already") && refused_with("Call Session.Leave first"));
    PURR_CHECK(said("notice: purr: Session.Ban: another machine") && said("notice: purr: Session.Open: this machine"));
    said_nothing_yet();
    step();
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED && !status().server);
    bench.input.keys[10 / 8] |= 1u << 10 % 8; // K: the game's own code asks
    run(0.2);
    memset(bench.input.keys, 0, sizeof bench.input.keys);
    run(0.1);
    static const char own[] = "notice: purr: Session.Kick: another machine runs this match, so this does nothing.";
    PURR_CHECK(said(own));
    const char *once = strstr(heard, own);
    PURR_CHECK(once && !strstr(once + 1, own));
    // In no match it's another sentence, and a leave is no refusal
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_END, NULL, 0u) && refused_with("Session.End: this machine is in no match"));
    bench_end();
}

// ...and on the machine that runs it, of a player it can't be done to: itself, one who isn't there, one never seen
PURR_TEST(embed_network_a_host_is_told_who_it_cannot_kick)
{
    char *argv[] = {program};
    bench_start(1, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(0.1);
    PURR_REQUIRE(status().server);
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_KICK, "out", status().player) && refused_with("is this machine's own"));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_BAN, "out", status().player) && refused_with("Call Session.End to"));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_KICK, "out", 0u) && refused_with("the player is nobody"));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_KICK, "out", 9u) && refused_with("player 9 isn't in the match"));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_BAN, "out", 9u) && refused_with("no player 9 has played"));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_UNBAN, NULL, 9u) && refused_with("player 9 isn't banned"));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 70000u) && refused_with("70000 is no port"));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_JOIN, "", 0u) && refused_with("Session.Join: the room's code is empty"));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_CONNECT, "10.0.0.1", 0u) && refused_with("is no port"));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_START, "Nowhere", 0u) && refused_with("no scene of the game is named \"Nowhere\""));
    PURR_CHECK(!purr_embed_request(bench.e, (purr_session_request_kind)77, NULL, 0u) && purr_embed_refused(bench.e)[0]);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED && status().server); // As it was
    bench_end();
}

// Every match that ended is said with its own reason and words, however many ended before a frame; the ones nobody
// asked about are the oldest
PURR_TEST(embed_network_each_disconnect_has_its_own_reason)
{
    char *argv[] = {program};
    bench_start(1, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(0.1);
    uint32_t why = 99u;
    PURR_CHECK(purr_embed_disconnect_next(bench.e, &why) == NULL);
    const uint32_t before = status().disconnects;
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_END, NULL, 0u)); // Ended...
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u)); // ...and left, before a frame
    step();
    PURR_CHECK(status().disconnects == before + 2u);
    const char *message = purr_embed_disconnect_next(bench.e, &why);
    PURR_CHECK(message && message[0] == '\0' && why == PURR_DISCONNECT_ENDED);
    PURR_CHECK(purr_embed_disconnect_next(bench.e, &why) && why == PURR_DISCONNECT_LEFT);
    PURR_CHECK(purr_embed_disconnect_next(bench.e, &why) == NULL);
    // Many more than are kept, unheard: the last ones, each once
    for (uint32_t i = 0; i < PURR_EMBED_DISCONNECTS + 3u; i++) {
        PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
        PURR_CHECK(purr_embed_request(bench.e, i % 2u ? PURR_REQUEST_LEAVE : PURR_REQUEST_END, NULL, 0u));
    }
    uint32_t heard_of = 0;
    while (purr_embed_disconnect_next(bench.e, &why)) {
        PURR_CHECK(why == ((heard_of + 3u) % 2u ? PURR_DISCONNECT_LEFT : PURR_DISCONNECT_ENDED));
        heard_of++;
    }
    PURR_CHECK(heard_of == PURR_EMBED_DISCONNECTS);
    bench_end();
}

// What this machine does in the match in the words every engine's window shows, and how fast its counts go: a match
// alone sends nothing, one with a guest sends and receives, and a new match starts from nothing
PURR_TEST(embed_network_says_what_it_does_and_how_fast)
{
    char network[] = "--network", bytes[] = "1023", host[] = "--host";
    char *argv[] = {program, network, bytes, host};
    bench_start(4, argv, 0.0, 0.0, 0.0);
    PURR_REQUIRE(bench.e != NULL);
    run(1.0);
    PURR_CHECK(strcmp(purr_embed_words(bench.e, PURR_WORDS_SESSION), "Hosting") == 0);
    PURR_CHECK(status().sent_rate == 0u && status().received_rate == 0u && status().again_rate == 0u);
    join_as(1u, 0u);
    RUN_UNTIL(3.0, purr_client_status_of(bench.clients[1]).state == PURR_SESSION_CONNECTED);
    run(1.0);
    // Against the counts themselves, over a second
    const purr_embed_status from = status();
    run(1.0);
    const purr_embed_status to = status();
    const double sent = (double)(to.sent_bytes - from.sent_bytes), received = (double)(to.received_bytes - from.received_bytes);
    PURR_CHECK(sent > 0.0 && received > 0.0);
    PURR_CHECK(to.sent_rate > sent * 0.8 && to.sent_rate < sent * 1.25);
    PURR_CHECK(to.received_rate > received * 0.8 && to.received_rate < received * 1.25);
    PURR_CHECK(to.ahead_ticks == to.predicted_tick - to.verified_tick);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    PURR_CHECK(strcmp(purr_embed_words(bench.e, PURR_WORDS_SESSION), "Offline") == 0);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    PURR_CHECK(status().sent_rate == 0u && status().received_rate == 0u);
    run(0.1);
    PURR_CHECK(strcmp(purr_embed_words(bench.e, PURR_WORDS_SESSION), "Playing alone") == 0);
    bench_end();
}
