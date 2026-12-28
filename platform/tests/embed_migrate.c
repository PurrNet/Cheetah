// Host migration on the network the other program supplies (purr/embed.h), with no Unity:
// platform/tests/embed_migrate.purr, whose settings say hostMigration, through the embed, with this file standing for
// that program's network and for the other machines' programs. The embed's state is the process's, so one machine of
// each match is the embed, and each of the others is a session of the engine's own of the same game
// (purr/session.h), run as a host program runs one: what purr/network.h does for a game's own network, this file
// does for them by hand. Between the machines is a carrier of the test's own, in made-up time.
//
// A place, as the embed writes one: the index of the player who takes the match over, four hex digits, then what
// the host's program said of where (here "to" and the machine's number, which is all this carrier needs).

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "embed_told.h"
#include "purr/platform.h"
#include "purr/run.h"
#include "purr/session.h"
#include "purr_test.h"

// ---------------------------------------------------------------------------
// What the embed's view saw of its match at the last frame (embed_migrate.purr's Show)

typedef struct tally {
    int ticks, joined, left, held;
} tally;

static tally seen;

void Seen(const int ticks, const int joined, const int left, const int held)
{
    seen = (tally){ticks, joined, left, held};
}

// ---------------------------------------------------------------------------
// The carrier: datagrams between machines, each a number. 0 is the embed. Nothing is lost or late, but what goes
// to or from a machine that is cut off.

#define MACHINES 4u
#define FLIGHTS 4096u

typedef struct flight {
    uint32_t from, to, size;
    uint8_t data[PURR_NET_MTU];
} flight;

static struct {
    flight *flights;
    uint32_t count;
    double now;
    bool cut[MACHINES]; // A machine nothing reaches and nothing comes from: it went without a word
} carrier;

static void carry(const uint32_t from, const uint32_t to, const void *data, const uint32_t size)
{
    if (from >= MACHINES || to >= MACHINES || !size || size > PURR_NET_MTU || carrier.cut[from] || carrier.cut[to]
        || carrier.count == FLIGHTS) return;
    flight *f = &carrier.flights[carrier.count++];
    f->from = from;
    f->to = to;
    f->size = size;
    memcpy(f->data, data, size);
}

// The next datagram for `to`, in the order they were sent
static bool arrive(const uint32_t to, flight *out)
{
    for (uint32_t i = 0; i < carrier.count; i++) {
        if (carrier.flights[i].to != to) continue;
        *out = carrier.flights[i];
        memmove(&carrier.flights[i], &carrier.flights[i + 1u], (carrier.count - i - 1u) * sizeof *carrier.flights);
        carrier.count--;
        return true;
    }
    return false;
}

// A machine's address on the carrier, to a session
static purr_address at(const uint32_t machine)
{
    return (purr_address){.kind = PURR_ADDRESS_NETWORK, .host = 100u + machine, .port = 0u};
}

static uint32_t numbers[MACHINES] = {0, 1, 2, 3};

static void machine_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    carry(*(const uint32_t *)self, to.host - 100u, data, size);
}

static uint32_t machine_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    for (flight f; arrive(*(const uint32_t *)self, &f);) {
        if (f.size > capacity) continue;
        memcpy(data, f.data, f.size);
        *from = at(f.from);
        return f.size;
    }
    return 0u;
}

static purr_transport transport_of(const uint32_t machine)
{
    return (purr_transport){.self = &numbers[machine], .send = machine_send, .receive = machine_receive};
}

// ---------------------------------------------------------------------------
// The machines: the embed with the program it is inside of, and the sessions with theirs

#define NOBODY UINT32_MAX

static struct {
    purr_embed *e;
    purr_embed_input input;
    purr_embed_network state;            // As the last frame left it
    uint32_t acted;                      // The asking the embed's program last acted on
    uint32_t reaches;                    // Joining: the machine its connection is to, NOBODY for none
    bool answers;                        // It does what an asking of a match that changed hands says
    uint32_t moved_hosts, moved_joins;   // Such askings seen, by what they asked
    char moved_text[PURR_MESSAGE_BYTES]; // ...and the last one's text

    purr_session *machines[MACHINES];    // The engine's own, 1 to 3
    bool held[MACHINES];                 // Whether each holds space
    bool frozen[MACHINES];               // Not updated: a machine that stopped
    uint32_t names[MACHINES];            // Hosting: the machine its program says takes the match over, NOBODY for none
    int connected[MACHINES], disconnected[MACHINES];
    purr_disconnect_reason gone[MACHINES];
    char keys[MACHINES][PURR_ROOM_KEY_LENGTH + 1]; // The place each was told, as it went there
    uint8_t batch[1u << 18];
} bench;

static char program_name[] = "embed";

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    *(Keys *)input = (Keys){.space = *(const bool *)user};
}

// What became of the embed's session, as its program hears it after each frame (embed_told.h)
static char became[1u << 12];

static void became_more(void)
{
    const size_t size = strlen(became);
    snprintf(became + size, sizeof became - size, "%s", told(bench.e));
}

static void bench_end(void);

static void bench_start(int argc, char **argv)
{
    if (bench.e) bench_end(); // A test that stopped at what it required left its machines: the next has its own
    memset(&bench, 0, offsetof(__typeof__(bench), batch));
    memset(&seen, 0, sizeof seen);
    became[0] = '\0';
    free(carrier.flights);
    memset(&carrier, 0, sizeof carrier);
    carrier.flights = malloc(FLIGHTS * sizeof *carrier.flights);
    bench.answers = true;
    bench.reaches = NOBODY;
    for (uint32_t i = 0; i < MACHINES; i++) bench.names[i] = NOBODY;
    for (uint32_t i = 1; i < MACHINES; i++) {
        bench.machines[i] = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample,
                                                                     .user = &bench.held[i]});
    }
    bench.e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = argc, .argv = argv});
    if (bench.e) purr_embed_network_of(bench.e, &bench.state);
}

static void bench_end(void)
{
    for (uint32_t i = 1; i < MACHINES; i++) purr_session_destroy(bench.machines[i]);
    purr_embed_destroy(bench.e);
    memset(&bench, 0, offsetof(__typeof__(bench), batch));
    free(carrier.flights);
    carrier.flights = NULL;
    carrier.count = 0;
}

static purr_embed_status status(void)
{
    purr_embed_status s;
    purr_embed_status_of(bench.e, &s);
    return s;
}

static purr_session_status status_of(const uint32_t machine)
{
    return purr_session_status_of(bench.machines[machine]);
}

// A machine's player in the match, as an index: -1 for none
static int32_t player_of(const uint32_t machine)
{
    if (machine == 0u) return (int32_t)status().player - 1;
    return purr_player_index(status_of(machine).client.player);
}

// The place a host's network says for `machine` to take the match over: "" while that machine plays nobody
static void place_for(const uint32_t machine, char out[PURR_ROOM_KEY_LENGTH + 1])
{
    out[0] = '\0';
    const int32_t player = machine < MACHINES ? player_of(machine) : -1;
    if (player >= 0) snprintf(out, PURR_ROOM_KEY_LENGTH + 1, "%04x" "to%u", (unsigned)player, (unsigned)machine);
}

// What the embed's match wrote since the last taking, sent as the network is: to the peer a host's record names
// (the machine's number, as its datagrams were handed in), or to the host this machine joined
static void take(void)
{
    uint32_t size = 0;
    const uint8_t *records = purr_embed_network_out(bench.e, &size);
    if (!records) return;
    for (uint32_t i = 0; i + 8u <= size;) {
        uint32_t head[2];
        memcpy(head, records + i, sizeof head);
        PURR_CHECK(head[1] > 0u && head[1] <= size - i - 8u);
        if (!head[1] || head[1] > size - i - 8u) break;
        const uint32_t to = bench.state.ask == PURR_EMBED_NETWORK_JOIN ? bench.reaches : head[0];
        if (to != NOBODY) carry(0u, to, records + i + 8u, head[1]);
        i += 8u + ((head[1] + 3u) & ~3u);
    }
}

// The embed's program, after a frame: where the state asks anew, it stops what it had and starts what is asked. A
// join's text, and a moved asking's, is "to" and the machine.
static void program(void)
{
    if (bench.state.serial == bench.acted) return;
    bench.acted = bench.state.serial;
    bench.reaches = NOBODY;
    if (bench.state.ask == PURR_EMBED_NETWORK_IDLE) return;
    const bool hosts = bench.state.ask == PURR_EMBED_NETWORK_HOST;
    if (bench.state.moved) {
        memcpy(bench.moved_text, bench.state.text, sizeof bench.moved_text);
        if (hosts) bench.moved_hosts++;
        else bench.moved_joins++;
        if (!bench.answers) return;
    }
    if (hosts) {
        purr_embed_network_address(bench.e, bench.acted, "to0"); // It listens
        return;
    }
    bench.reaches = (uint32_t)(bench.state.text[2] - '0');
    purr_embed_network_peer(bench.e, bench.acted, 0u, true);
    if (bench.state.moved) purr_embed_network_address(bench.e, bench.acted, bench.state.text);
}

// A session's program, after its update: a match that lost its host goes where the place says, as
// purr_network_match_after has a game's own network do; and one this machine hosts says its place
static void program_of(const uint32_t machine)
{
    purr_session *m = bench.machines[machine];
    char code[PURR_ROOM_CODE_LENGTH + 1], key[PURR_ROOM_KEY_LENGTH + 1];
    if (purr_session_migrating(m, code, key)) {
        memcpy(bench.keys[machine], key, sizeof key);
        char player[5] = {key[0], key[1], key[2], key[3], '\0'};
        const uint32_t to = (uint32_t)(key[6] - '0');
        if ((int32_t)strtoul(player, NULL, 16) == player_of(machine)) {
            purr_session_take_over(m, transport_of(machine), carrier.now);
        } else {
            purr_session_join(m, transport_of(machine), at(to), carrier.now);
        }
        return;
    }
    if (status_of(machine).server) {
        char place[PURR_ROOM_KEY_LENGTH + 1];
        place_for(bench.names[machine], place);
        purr_session_set_room(m, place[0] ? "222222" : "", place);
    }
}

// One frame of a 60th of a second on every machine
static void step(void)
{
    carrier.now += 1.0 / 60.0;
    purr_embed_network_of(bench.e, &bench.state); // As it is now: a test may have changed it since the frame
    uint32_t size = 0, count = 0;
    for (flight f; size + 8u + PURR_NET_MTU <= sizeof bench.batch && arrive(0u, &f);) {
        const uint32_t head[2] = {f.from, f.size};
        memcpy(bench.batch + size, head, sizeof head);
        memcpy(bench.batch + size + 8u, f.data, f.size);
        memset(bench.batch + size + 8u + f.size, 0, ((f.size + 3u) & ~3u) - f.size);
        size += 8u + ((f.size + 3u) & ~3u);
        count++;
    }
    if (count) (void)purr_embed_network_in(bench.e, bench.state.serial, bench.batch, size);
    purr_embed_frame(bench.e, 1.0f / 60.0f, &bench.input, 800.0f, 600.0f);
    take();
    purr_embed_network_of(bench.e, &bench.state);
    program();
    became_more();
    for (uint32_t i = 1; i < MACHINES; i++) {
        purr_session *m = bench.machines[i];
        if (!m || bench.frozen[i]) continue;
        purr_session_update(m, carrier.now);
        purr_session_event e;
        while (purr_session_next_event(m, &e)) {
            if (e.kind == PURR_SESSION_REPLACED_EVENT) continue; // Left for another: nothing said
            if (e.kind == PURR_SESSION_CONNECTED_EVENT) {
                bench.connected[i]++;
            } else {
                bench.disconnected[i]++;
                bench.gone[i] = e.reason;
            }
        }
        program_of(i);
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

static void hold_space(const bool held)
{
    // Space comes after the 26 letters and 10 digits, in purr_keyboard's order
    if (held) bench.input.keys[36 / 8] |= (uint8_t)(1u << 36 % 8);
    else bench.input.keys[36 / 8] &= (uint8_t)~(1u << 36 % 8);
}

// What the game and its host said so far, as the other program reads it (purr_embed_log_next): a line each, the game's
// with "game: " before it and the host's problems with "problem: ". How many times `part` is in it.
static char heard[1u << 16];
static size_t heard_size;

static int said(const char *part)
{
    for (purr_embed_said line; purr_embed_log_next(NULL, &line);) {
        const char *kind = line.kind == PURR_EMBED_LOG_GAME ? "game: " : "problem: ";
        const int n = snprintf(heard + heard_size, sizeof heard - heard_size, "%s%s\n", kind, line.text);
        if (n > 0 && (size_t)n < sizeof heard - heard_size) heard_size += (size_t)n;
        else heard[heard_size] = '\0';
    }
    int times = 0;
    for (const char *found = heard; part[0] && (found = strstr(found, part)) != NULL; found += strlen(part)) times++;
    return times;
}

static void said_nothing_yet(void)
{
    (void)said("");
    heard_size = 0;
    heard[0] = '\0';
}

// Machine 1 hosts a match on its own network, which the embed (through its program's) and machine 2 join: three
// players, the host's first.
static void three_with_another_host(void)
{
    char network[] = "--network", bytes[] = "1023";
    char *argv[] = {program_name, network, bytes, (char *)"--start"};
    bench_start(4, argv);
    PURR_REQUIRE(bench.e != NULL);
    purr_session_start(bench.machines[1], NULL, carrier.now);
    PURR_REQUIRE(purr_session_open(bench.machines[1], transport_of(1u)));
    run(0.2);
    PURR_CHECK(bench.state.migrates && !bench.state.moved); // The game's matches change hands
    said_nothing_yet(); // (The match it played alone until now said "here" once; joining leaves it)
    PURR_REQUIRE(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "to1", 0u));
    purr_session_join(bench.machines[2], transport_of(2u), at(1u), carrier.now);
    RUN_UNTIL(3.0, status().state == PURR_SESSION_CONNECTED && status_of(2u).client.state == PURR_SESSION_CONNECTED
                       && seen.joined == 3);
    PURR_REQUIRE(status().state == PURR_SESSION_CONNECTED && !status().server);
    PURR_REQUIRE(status_of(2u).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(seen.joined == 3 && seen.left == 0);
    PURR_CHECK(said("game: here") == 1 && bench.state.ask == PURR_EMBED_NETWORK_JOIN && !bench.state.moved);
    said_nothing_yet(); // From here: what the game hears of the match it is in
    RUN_UNTIL(1.0, strcmp(told_players(bench.e), "1 2 3") == 0);
    PURR_CHECK(strcmp(told_players(bench.e), "1 2 3") == 0 && strstr(became, ": ok to1\n") != NULL);
    became[0] = '\0';
}

// The match goes on, on machine `host`, with the embed and machine 2 the players they were and machine 1's gone
static void went_on(const uint32_t host, const uint32_t embed_player, const uint32_t other_player, const int ticks)
{
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED && status().player == embed_player);
    PURR_CHECK((status().server != 0) == (host == 0u));
    PURR_CHECK(status_of(2u).client.state == PURR_SESSION_CONNECTED && status_of(2u).client.player.id == other_player);
    PURR_CHECK(status_of(2u).server == (host == 2u));
    PURR_CHECK(seen.joined == 3);         // No one joined again
    PURR_CHECK(seen.left == 1);           // The host that went
    PURR_CHECK(seen.ticks > ticks + 60);  // The match went on from where it was
    // The game heard nothing more: this machine connected once, as it joined, and never left. The other
    // machine's program the same
    PURR_CHECK(said("game: here") == 0 && said("game: gone") == 0);
    PURR_CHECK(bench.connected[2] == 1 && bench.disconnected[2] == 0);
    // What others join the match by now is what the program said of it
    char room[8];
    snprintf(room, sizeof room, "to%u", (unsigned)host);
    PURR_CHECK(strcmp(status().room, room) == 0);
    // ...and its program the same of the session: who runs it now, where, and who went, once each, and no more
    char want[64];
    snprintf(want, sizeof want, "host %u\n", host == 0u);
    PURR_CHECK(strstr(became, want) != NULL);
    snprintf(want, sizeof want, "room %s\n", room);
    PURR_CHECK(strstr(became, want) != NULL);
    snprintf(want, sizeof want, "left %u\n", 6u - (unsigned)embed_player - (unsigned)other_player);
    PURR_CHECK(strstr(became, want) != NULL);
    int lines = 0;
    for (const char *c = became; *c; c++) lines += *c == '\n';
    PURR_CHECK(lines == 3);
    if (lines != 3) printf("became: %s", became);
    // Both play in it: each one's input reaches the world this machine's views see
    const int before = seen.held;
    hold_space(true);
    run(0.5);
    hold_space(false);
    run(0.5);
    PURR_CHECK(seen.held - before >= 25 && seen.held - before <= 35);
    const int other = seen.held;
    bench.held[2] = true;
    run(0.5);
    bench.held[2] = false;
    run(0.5);
    PURR_CHECK(seen.held - other >= 25 && seen.held - other <= 35);
    PURR_CHECK(status().resyncs == 0u);
}

// The host leaves, having named the other player: the embed's state asks to join where that one hosts, the program
// reaches it, and this machine plays on as the player it was.
PURR_TEST(embed_migrate_follows_the_player_its_host_named)
{
    three_with_another_host();
    bench.names[1] = 2u;
    run(1.0);
    const uint32_t me = status().player, other = status_of(2u).client.player.id;
    const int ticks = seen.ticks;
    const uint32_t joined = bench.state.serial;
    purr_session_leave(bench.machines[1]);
    RUN_UNTIL(3.0, bench.moved_joins == 1u && status().state == PURR_SESSION_CONNECTED && bench.state.connected);
    PURR_CHECK(bench.moved_joins == 1u && bench.moved_hosts == 0u && strcmp(bench.moved_text, "to2") == 0);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_JOIN && bench.state.moved && bench.state.serial != joined);
    run(2.0);
    went_on(2u, me, other, ticks);
    char place[PURR_ROOM_KEY_LENGTH + 1];
    snprintf(place, sizeof place, "%04x" "to2", (unsigned)(other - 1u));
    PURR_CHECK(strcmp(bench.keys[2], place) == 0);
    bench_end();
}

// The host leaves, having named this machine's player: the embed's state asks to host where the place says, the
// program listens and says what the match is joined by, and the match goes on here with the other player in it.
PURR_TEST(embed_migrate_takes_the_match_over_where_it_was_named)
{
    three_with_another_host();
    bench.names[1] = 0u;
    purr_embed_travel_keep(bench.e, 10.0f);
    run(3.0);
    purr_embed_travel before;
    purr_embed_travel_of(bench.e, &before);
    PURR_REQUIRE(before.last > 120u);
    const uint32_t me = status().player, other = status_of(2u).client.player.id;
    const int ticks = seen.ticks;
    purr_session_leave(bench.machines[1]);
    RUN_UNTIL(3.0, bench.moved_hosts == 1u && status().server);
    PURR_CHECK(bench.moved_hosts == 1u && bench.moved_joins == 0u && strcmp(bench.moved_text, "to0") == 0);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.moved && bench.state.port == 0u);
    run(2.0);
    // Compare the new history before went_on plays two more seconds of input on both machines.
    purr_embed_travel after;
    purr_embed_travel_of(bench.e, &after);
    PURR_CHECK(after.first == 0u && after.last > 0u && after.last < before.last);
    went_on(0u, me, other, ticks);
    // A match it runs now: it names who takes it on next, as any host's program does
    PURR_CHECK(purr_embed_network_place(bench.e, bench.state.serial, 2u, "to2"));
    bench_end();
}

// The host stops without a word. Its program tells the embed the connection is gone, either way it has of saying
// so; the match waits to change hands instead of ending, and goes on where the host had said. The other player
// finds out by the host's silence, five seconds on.
static void host_stops_answering(const bool by_failed)
{
    three_with_another_host();
    bench.names[1] = 0u;
    run(1.0);
    const uint32_t me = status().player, other = status_of(2u).client.player.id;
    const int ticks = seen.ticks;
    carrier.cut[1] = bench.frozen[1] = true;
    run(0.1);
    if (by_failed) {
        PURR_CHECK(purr_embed_network_failed(bench.e, bench.state.serial, PURR_DISCONNECT_TIMED_OUT, "The host at to1 stopped answering."));
    } else {
        PURR_CHECK(purr_embed_network_peer(bench.e, bench.state.serial, 0u, false));
    }
    // Still in the match, connecting, as the player it was: nothing ended
    PURR_CHECK(status().state == PURR_SESSION_CONNECTING && status().player == me);
    RUN_UNTIL(1.0, bench.moved_hosts == 1u && status().server && status().state == PURR_SESSION_CONNECTED);
    PURR_CHECK(bench.moved_hosts == 1u && status().server && status().state == PURR_SESSION_CONNECTED);
    // The other player plays on against the host that says nothing until its silence has lasted, and goes to
    // the place then
    PURR_CHECK(!bench.keys[2][0] && status_of(2u).client.state == PURR_SESSION_CONNECTED);
    RUN_UNTIL(8.0, bench.keys[2][0] && status_of(2u).client.state == PURR_SESSION_CONNECTED && seen.left == 1);
    PURR_CHECK(bench.keys[2][0] && bench.disconnected[2] == 0);
    run(2.0);
    went_on(0u, me, other, ticks);
    bench_end();
}

PURR_TEST(embed_migrate_a_host_whose_connection_failed_is_a_host_that_went)
{
    host_stops_answering(true);
}

PURR_TEST(embed_migrate_a_host_whose_connection_closed_is_a_host_that_went)
{
    host_stops_answering(false);
}

// A host that named nobody: its going ends the match here as it always did, with the program's words.
PURR_TEST(embed_migrate_a_host_that_named_nobody_ends_the_match_as_before)
{
    three_with_another_host();
    run(1.0);
    carrier.cut[1] = bench.frozen[1] = true;
    PURR_CHECK(purr_embed_network_failed(bench.e, bench.state.serial, PURR_DISCONNECT_TIMED_OUT, "The host at to1 stopped answering."));
    run(0.2);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE && bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    PURR_CHECK(said("game: gone TimedOut: The host at to1 stopped answering.") == 1);
    PURR_CHECK(bench.moved_hosts == 0u && bench.moved_joins == 0u);
    bench_end();
}

// The embed hosts and its program names who takes the match over: a player's machine and where, which every player
// is told as one place. When the embed leaves, that player hosts and the other joins it.
PURR_TEST(embed_migrate_a_host_says_who_takes_the_match_over)
{
    char network[] = "--network", bytes[] = "1023", host[] = "--host";
    char *argv[] = {program_name, network, bytes, host};
    bench_start(4, argv);
    PURR_REQUIRE(bench.e != NULL);
    step();
    PURR_REQUIRE(bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.migrates && !bench.state.moved);
    const uint32_t serial = bench.state.serial;
    purr_session_join(bench.machines[1], transport_of(1u), at(0u), carrier.now);
    purr_session_join(bench.machines[2], transport_of(2u), at(0u), carrier.now);
    // Nobody plays from the peer yet: nobody is named, and the program asks again
    PURR_CHECK(!purr_embed_network_place(bench.e, serial, 2u, "to2"));
    // ...every frame, as here. A player is named once the server has heard that it has the world, which is after
    // the player's machine has it and never before: one named without the world could take nothing over. 28
    // letters and digits are a place
    bool named = false;
    RUN_UNTIL(3.0, (named = purr_embed_network_place(bench.e, serial, 2u, "a123456789012345678901234567")));
    PURR_CHECK(named && status_of(2u).client.state == PURR_SESSION_CONNECTED);
    RUN_UNTIL(3.0, seen.joined == 3 && status_of(1u).client.state == PURR_SESSION_CONNECTED
                       && status_of(2u).client.state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(seen.joined == 3);
    PURR_CHECK(purr_embed_network_place(bench.e, serial, 2u, "a123456789012345678901234567"));
    // What isn't a place, or isn't this network's to say, names nobody
    PURR_CHECK(!purr_embed_network_place(bench.e, serial + 1u, 2u, "to2"));                 // Another asking's
    PURR_CHECK(!purr_embed_network_place(bench.e, serial, 3u, "to3"));                      // A peer nobody plays from
    PURR_CHECK(!purr_embed_network_place(bench.e, serial, 2u, "to-2"));                     // Not letters and digits
    PURR_CHECK(!purr_embed_network_place(bench.e, serial, 2u, "a1234567890123456789012345678")); // 29: one too many
    PURR_CHECK(purr_embed_network_place(bench.e, serial, 2u, "to2"));
    run(1.0);
    const uint32_t first = status_of(1u).client.player.id, second = status_of(2u).client.player.id;
    PURR_REQUIRE(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    take();
    RUN_UNTIL(3.0, status_of(2u).server && status_of(1u).client.state == PURR_SESSION_CONNECTED && bench.keys[1][0]);
    run(1.0);
    char place[PURR_ROOM_KEY_LENGTH + 1];
    snprintf(place, sizeof place, "%04x" "to2", (unsigned)(second - 1u));
    PURR_CHECK(strcmp(bench.keys[1], place) == 0 && strcmp(bench.keys[2], place) == 0);
    PURR_CHECK(status_of(2u).server && status_of(2u).client.player.id == second);
    PURR_CHECK(status_of(1u).client.state == PURR_SESSION_CONNECTED && !status_of(1u).server
               && status_of(1u).client.player.id == first);
    PURR_CHECK(bench.disconnected[1] == 0 && bench.disconnected[2] == 0);
    const purr_world *world = purr_session_server_world(bench.machines[2]);
    PURR_REQUIRE(world != NULL);
    PURR_CHECK(world->Tally.joined == 3 && world->Tally.left == 1);
    bench_end();
}

// Nobody named, and a player named who then left: the embed's leaving ends the match for its players, as a match
// with no migration ends.
PURR_TEST(embed_migrate_a_host_that_names_nobody_or_a_player_who_left_hands_nothing_on)
{
    char network[] = "--network", bytes[] = "1023", host[] = "--host";
    char *argv[] = {program_name, network, bytes, host};
    bench_start(4, argv);
    PURR_REQUIRE(bench.e != NULL);
    step();
    const uint32_t serial = bench.state.serial;
    purr_session_join(bench.machines[1], transport_of(1u), at(0u), carrier.now);
    purr_session_join(bench.machines[2], transport_of(2u), at(0u), carrier.now);
    RUN_UNTIL(3.0, seen.joined == 3 && status_of(1u).client.state == PURR_SESSION_CONNECTED
                       && status_of(2u).client.state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(seen.joined == 3);
    RUN_UNTIL(1.0, purr_embed_network_place(bench.e, serial, 2u, "to2"));
    PURR_CHECK(purr_embed_network_place(bench.e, serial, 2u, "to2"));
    run(0.5);
    // The one named leaves the match: nobody is named from then on, though the program said nothing new
    purr_session_leave(bench.machines[2]);
    RUN_UNTIL(2.0, seen.left == 1);
    run(0.5);
    PURR_REQUIRE(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    take();
    RUN_UNTIL(2.0, bench.disconnected[1] == 1);
    PURR_CHECK(bench.disconnected[1] == 1 && bench.gone[1] == PURR_DISCONNECT_SERVER_LEFT && !bench.keys[1][0]);
    bench_end();
}

// The place leads nowhere: a program that never reaches the new host is given 30 seconds, and one that says it
// can't ends the match at once with its words. Either way nothing is asked of the network afterwards.
PURR_TEST(embed_migrate_gives_up_where_the_new_host_is_not_found)
{
    three_with_another_host();
    bench.names[1] = 2u;
    bench.answers = false;
    run(1.0);
    purr_session_leave(bench.machines[1]);
    RUN_UNTIL(3.0, bench.moved_joins == 1u);
    PURR_REQUIRE(bench.moved_joins == 1u && bench.state.ask == PURR_EMBED_NETWORK_JOIN && bench.state.moved);
    run(25.0);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTING && said("game: gone") == 0); // Still looking
    RUN_UNTIL(10.0, said("game: gone TimedOut") == 1);
    PURR_CHECK(said("game: gone TimedOut") == 1 && status().state == PURR_SESSION_OFFLINE);
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    bench_end();

    three_with_another_host();
    bench.names[1] = 2u;
    bench.answers = false;
    run(1.0);
    purr_session_leave(bench.machines[1]);
    RUN_UNTIL(3.0, bench.moved_joins == 1u);
    PURR_REQUIRE(bench.moved_joins == 1u);
    PURR_CHECK(purr_embed_network_failed(bench.e, bench.state.serial, PURR_DISCONNECT_FAILED, "Nothing answers at 10.0.0.7:5000."));
    run(0.1);
    PURR_CHECK(said("game: gone Failed: Nothing answers at 10.0.0.7:5000.") == 1 && status().state == PURR_SESSION_OFFLINE);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    bench_end();
}

// The machine named can't host where the place says (its port is another program's), or its player leaves while
// the match waits: the match ends here, and nothing is asked of the network afterwards.
PURR_TEST(embed_migrate_a_take_over_that_fails_or_is_left_ends_here)
{
    three_with_another_host();
    bench.names[1] = 0u;
    bench.answers = false;
    run(1.0);
    purr_session_leave(bench.machines[1]);
    RUN_UNTIL(3.0, bench.moved_hosts == 1u);
    PURR_REQUIRE(bench.moved_hosts == 1u && bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.moved);
    run(0.5);
    PURR_CHECK(!status().server && status().state == PURR_SESSION_CONNECTING); // Not until the program listens
    PURR_CHECK(purr_embed_network_failed(bench.e, bench.state.serial, PURR_DISCONNECT_FAILED, "Port 5000 is taken."));
    run(0.1);
    PURR_CHECK(said("game: gone Failed: Port 5000 is taken.") == 1 && status().state == PURR_SESSION_OFFLINE);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    bench_end();

    three_with_another_host();
    bench.names[1] = 0u;
    bench.answers = false;
    run(1.0);
    purr_session_leave(bench.machines[1]);
    RUN_UNTIL(3.0, bench.moved_hosts == 1u);
    PURR_REQUIRE(bench.moved_hosts == 1u);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    run(0.1);
    PURR_CHECK(said("game: gone Left") == 1 && status().state == PURR_SESSION_OFFLINE);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    bench_end();
}
