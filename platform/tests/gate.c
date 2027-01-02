// The gate (purr/gate.h): a player whose proof the host's program checks, before a session and before a host of
// matches, over a network that loses, reorders and repeats; and what a machine that isn't that player can do.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/gate.h"
#include "purr/hosting.h"
#include "purr/sha256.h"
#include "purr_test.h"

#define JOINERS 6

typedef struct joiner {
    purr_transport wire; // What its gate sends and hears through
    purr_gate *gate;
    purr_client *client;
    purr_hosting_client *admission;
    uint8_t proof[PURR_PROOF_BYTES];
    uint32_t size, asked;
    const char *fails;
    bool silent;
} joiner;

// A wire that keeps the last datagrams that went out, for a machine that listens
static struct { uint8_t data[64][PURR_NET_MTU]; uint32_t size[64], count; } heard;

typedef struct tap { purr_transport inner; } tap;
static void tap_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    const tap *t = self;
    const uint32_t i = heard.count++ % 64u;
    memcpy(heard.data[i], data, size);
    heard.size[i] = size;
    t->inner.send(t->inner.self, to, data, size);
}
static uint32_t tap_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    const tap *t = self;
    return t->inner.receive(t->inner.self, from, data, capacity);
}
static void tap_close(void *self)
{
    tap *t = self;
    t->inner.close(t->inner.self);
    free(t);
}

static purr_loopback *net;
static purr_gate *door;
static purr_server *server;
static purr_hosting *host;
static joiner joiners[JOINERS];
static double now;
static uint32_t checks, ignored;
static bool deaf; // The host's program checks nothing
static uint64_t random_id, seed = 7;

static uint64_t entropy(void) { return ++random_id; }

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){.step = 1};
}

static purr_transport tapped(const purr_transport inner)
{
    tap *t = malloc(sizeof *t);
    if (!t) abort();
    t->inner = inner;
    return (purr_transport){.self = t, .send = tap_send, .receive = tap_receive, .close = tap_close};
}

static void begin(const purr_net_conditions conditions)
{
    now = 10.0;
    checks = ignored = 0;
    deaf = false;
    memset(joiners, 0, sizeof joiners);
    memset(&heard, 0, sizeof heard);
    net = purr_loopback_create(seed);
    purr_loopback_set_conditions(net, conditions);
    purr_loopback_set_time(net, now);
    door = purr_gate_create(purr_loopback_endpoint(net, 1), true, (purr_address){0}, now);
    server = NULL;
    host = NULL;
}

static void serve(void)
{
    const purr_server_desc d = {.game = &purr_game_api, .transports = {purr_gate_transport(door)},
        .identity_user = door, .identity = purr_gate_identity, .entropy = entropy};
    server = purr_server_create(&d, now);
}

static void serve_matches(void)
{
    const purr_hosting_desc d = {.game = &purr_game_api, .transport = purr_gate_transport(door), .max_matches = 4,
        .max_connections = 8, .entropy = entropy, .identity_user = door, .identity = purr_gate_identity,
        .allow_anonymous_create = true, .allow_anonymous_join = true};
    host = purr_hosting_create(&d, now);
}

static joiner *arrive(const uint32_t i, const char *proof)
{
    joiner *j = &joiners[i];
    j->size = (uint32_t)strlen(proof);
    memcpy(j->proof, proof, j->size);
    j->wire = tapped(purr_loopback_endpoint(net, 2u + i));
    j->gate = purr_gate_create(j->wire, false, purr_loopback_address(1), now);
    return j;
}

static void join(joiner *j, const uint64_t cookie)
{
    const purr_client_desc d = {.game = &purr_game_api, .transport = purr_gate_transport(j->gate),
        .server = purr_loopback_address(1), .sample = sample, .lead = 2, .cookie = cookie};
    j->client = purr_client_create(&d, now);
}

static void request_match(joiner *j, const uint64_t nonce)
{
    purr_hosting_client_desc d = {.transport = purr_gate_transport(j->gate), .server = purr_loopback_address(1), .nonce = nonce};
    memcpy(d.simulation, purr_game_api.simulation, 32);
    j->admission = purr_hosting_client_create(&d, now);
}

// "ok:<account>..." is let in as that account, and anything else is told it isn't
static void check_proofs(void)
{
    purr_gate_check c;
    while (!deaf && purr_gate_next(door, &c)) {
        checks++;
        char text[PURR_PROOF_BYTES + 1];
        memcpy(text, c.proof, c.size);
        text[c.size] = 0;
        const bool good = strncmp(text, "ok:", 3) == 0;
        PURR_CHECK(good ? purr_gate_answer(door, c.id, text + 3, (uint32_t)strcspn(text + 3, ","), NULL)
                        : purr_gate_answer(door, c.id, NULL, 0, "That ticket is no good: sign in again."));
        PURR_CHECK(!purr_gate_answer(door, c.id, "again", 5, NULL));
    }
}

static void run(const double seconds)
{
    const double until = now + seconds;
    while (now < until) {
        now += 0.01;
        purr_loopback_set_time(net, now);
        for (uint32_t i = 0; i < JOINERS; i++) {
            joiner *j = &joiners[i];
            if (!j->gate) continue;
            purr_gate_update(j->gate, now);
            if (purr_gate_asked(j->gate)) {
                j->asked++;
                if (j->fails) purr_gate_fail(j->gate, j->fails);
                else if (!j->silent) PURR_CHECK(purr_gate_prove(j->gate, j->proof, j->size));
            }
            if (j->client) purr_client_update(j->client, now);
            if (j->admission) purr_hosting_client_update(j->admission, now);
        }
        purr_gate_update(door, now);
        check_proofs();
        if (server) purr_server_update(server, now);
        if (host) purr_hosting_update(host, now);
    }
}

static void leave(joiner *j)
{
    if (j->client) purr_client_destroy(j->client);
    if (j->admission) purr_hosting_client_destroy(j->admission);
    else if (j->gate && !j->client) {
        const purr_transport t = purr_gate_transport(j->gate);
        t.close(t.self);
    }
    purr_gate_destroy(j->gate);
    *j = (joiner){0};
}

static void finish(void)
{
    for (uint32_t i = 0; i < JOINERS; i++) leave(&joiners[i]);
    if (server) purr_server_destroy(server);
    if (host) purr_hosting_destroy(host);
    purr_gate_destroy(door);
    purr_loopback_destroy(net);
}

static bool in(const joiner *j) { return purr_client_status_of(j->client).state == PURR_SESSION_CONNECTED; }

static bool listened(const char *text)
{
    const uint32_t n = (uint32_t)strlen(text);
    for (uint32_t i = 0; i < 64 && i < heard.count; i++) {
        for (uint32_t at = 0; at + n <= heard.size[i]; at++) {
            if (memcmp(heard.data[i] + at, text, n) == 0) return true;
        }
    }
    return false;
}

PURR_TEST(gate_a_proof_lets_the_player_in_as_its_account)
{
    begin((purr_net_conditions){.latency = 0.03, .jitter = 0.02, .loss = 0.2});
    serve();
    joiner *a = arrive(0, "ok:anna,a ticket"), *b = arrive(1, "ok:bert,a ticket");
    join(a, 0);
    join(b, 0);
    run(4);
    PURR_CHECK(in(a) && in(b));
    PURR_CHECK(checks == 2 && a->asked == 1 && b->asked == 1);
    PURR_CHECK(!listened("a ticket"));
    uint8_t identity[32], anna[32];
    purr_sha256_of("anna", 4, anna);
    PURR_CHECK(purr_server_player_identity(server, purr_client_status_of(a->client).player, identity));
    PURR_CHECK(memcmp(identity, anna, 32) == 0);
    finish();
}

PURR_TEST(gate_the_longest_proof_goes_and_a_longer_one_is_said)
{
    begin((purr_net_conditions){.latency = 0.02, .jitter = 0.02, .loss = 0.3});
    serve();
    joiner *a = arrive(0, "ok:anna,");
    memset(a->proof + a->size, 'x', PURR_PROOF_BYTES - a->size);
    a->size = PURR_PROOF_BYTES;
    join(a, 0);
    joiner *b = arrive(1, "");
    b->silent = true;
    join(b, 0);
    run(6);
    PURR_CHECK(in(a));
    static uint8_t long_one[PURR_PROOF_BYTES + 1];
    PURR_CHECK(!purr_gate_prove(b->gate, long_one, sizeof long_one));
    PURR_CHECK(strstr(purr_gate_denied(b->gate), "4,096"));
    finish();
}

PURR_TEST(gate_an_empty_proof_is_checked_too)
{
    begin((purr_net_conditions){0});
    serve();
    joiner *a = arrive(0, "");
    join(a, 0);
    run(1);
    PURR_CHECK(checks == 1 && !in(a) && purr_gate_denied(a->gate));
    finish();
}

PURR_TEST(gate_a_denied_player_reads_why)
{
    begin((purr_net_conditions){.latency = 0.03, .loss = 0.3});
    serve();
    joiner *a = arrive(0, "a bad ticket"), *b = arrive(1, "ok:bert");
    b->fails = "Steam isn't running: start it and join again.";
    join(a, 0);
    join(b, 0);
    run(4);
    PURR_CHECK(!in(a) && checks == 1);
    PURR_CHECK(purr_gate_denied(a->gate) && strcmp(purr_gate_denied(a->gate), "That ticket is no good: sign in again.") == 0);
    PURR_CHECK(strcmp(purr_gate_denied(b->gate), "Steam isn't running: start it and join again.") == 0);
    finish();
}

PURR_TEST(gate_waits_for_both_programs_and_gives_up_in_words)
{
    begin((purr_net_conditions){.latency = 0.02});
    serve();
    joiner *a = arrive(0, "ok:anna"), *b = arrive(1, "ok:bert");
    b->silent = true;
    deaf = true;
    join(a, 0);
    join(b, 0);
    run(12); // Longer than a server that says nothing is waited for
    PURR_CHECK(purr_client_status_of(a->client).state == PURR_SESSION_CONNECTING);
    PURR_CHECK(purr_client_status_of(b->client).state == PURR_SESSION_CONNECTING);
    PURR_CHECK(!purr_gate_denied(a->gate) && !purr_gate_denied(b->gate));
    deaf = false;
    run(2);
    PURR_CHECK(in(a));
    run(20);
    PURR_CHECK(purr_gate_denied(b->gate) && strstr(purr_gate_denied(b->gate), "took too long"));
    deaf = true;
    joiner *c = arrive(2, "ok:carl");
    join(c, 0);
    run(33);
    PURR_CHECK(purr_gate_denied(c->gate) && strstr(purr_gate_denied(c->gate), "The server took too long"));
    finish();
}

// A level that loads for longer than anyone is waited for, as a machine asks to join, as it's checked and as it's let in:
// nobody was silent meanwhile, as nobody could be heard
PURR_TEST(gate_a_machine_that_stood_still_has_waited_for_nobody)
{
    const double still = 100.0;
    for (int matches = 0; matches < 2; matches++) {
        begin((purr_net_conditions){.latency = 0.02});
        if (matches) serve_matches();
        else serve();
        joiner *a = arrive(0, "ok:anna");
        a->silent = true;
        if (matches) request_match(a, 5);
        else join(a, 0);
        now += still; // Before anything of it was sent
        run(1);
        PURR_REQUIRE(a->asked == 1 && !purr_gate_denied(a->gate));
        now += still; // ...while the program finds out who it is
        run(0.1);
        PURR_REQUIRE(!purr_gate_denied(a->gate));
        deaf = true;
        PURR_CHECK(purr_gate_prove(a->gate, a->proof, a->size));
        run(1);
        now += still; // ...and while the server's does
        run(1);
        PURR_REQUIRE(!purr_gate_denied(a->gate) && checks == 0);
        deaf = false;
        run(1);
        PURR_CHECK(checks == 1);
        PURR_CHECK(matches ? purr_hosting_client_result(a->admission) == PURR_HOSTING_ACCEPTED : in(a));
        finish();
    }
}

// ...but an address nobody answers at is given up on after the ten seconds it could have
PURR_TEST(gate_a_server_nobody_runs_is_given_up_on)
{
    begin((purr_net_conditions){.latency = 0.02});
    joiner *a = arrive(0, "ok:anna");
    request_match(a, 5);
    now += 100.0; // One of them
    run(8.5);
    PURR_CHECK(purr_hosting_client_result(a->admission) == PURR_HOSTING_PENDING);
    run(1);
    PURR_CHECK(purr_hosting_client_result(a->admission) == PURR_HOSTING_TIMED_OUT);
    finish();
}

PURR_TEST(gate_another_account_cannot_take_a_players_slot_and_the_same_one_comes_back)
{
    begin((purr_net_conditions){.latency = 0.02});
    serve();
    joiner *a = arrive(0, "ok:anna"), *b = arrive(1, "ok:bert");
    join(a, 0);
    run(1);
    const purr_client_status first = purr_client_status_of(a->client);
    PURR_CHECK(first.state == PURR_SESSION_CONNECTED && first.cookie);
    join(b, first.cookie);
    run(1);
    PURR_CHECK(purr_client_status_of(b->client).reason == PURR_DISCONNECT_DENIED && in(a));
    leave(a);
    run(1);
    joiner *c = arrive(2, "ok:anna");
    join(c, 0);
    run(2);
    PURR_CHECK(in(c) && purr_player_equal(purr_client_status_of(c->client).player, first.player));
    finish();
}

PURR_TEST(gate_new_accounts_use_unused_slots_before_replacing_an_absent_account)
{
    begin((purr_net_conditions){.latency = 0.02});
    serve();
    joiner *anna = arrive(0, "ok:anna");
    join(anna, 0);
    join(arrive(1, "ok:bert"), 0);
    join(arrive(2, "ok:carol"), 0);
    run(2);
    PURR_CHECK(in(anna) && in(&joiners[1]) && in(&joiners[2]));
    const purr_client_status first = purr_client_status_of(anna->client);
    leave(anna);
    run(1);

    joiner *dan = arrive(3, "ok:dan");
    join(dan, 0);
    run(1);
    PURR_CHECK(in(dan) && !purr_player_equal(purr_client_status_of(dan->client).player, first.player));

    // All four slots have now been used. Only Anna's is vacant.
    joiner *eva = arrive(4, "ok:eva");
    join(eva, 0);
    run(1);
    const purr_client_status next = purr_client_status_of(eva->client);
    PURR_CHECK(in(eva) && purr_player_equal(next.player, first.player));
    PURR_CHECK(next.cookie && next.cookie != first.cookie);
    uint8_t identity[32], expected[32];
    purr_sha256_of("eva", 3, expected);
    PURR_CHECK(purr_server_player_identity(server, first.player, identity) && memcmp(identity, expected, 32) == 0);

    joiner *back = arrive(5, "ok:anna");
    join(back, first.cookie);
    run(1);
    PURR_CHECK(purr_client_status_of(back->client).reason == PURR_DISCONNECT_FULL && in(eva));
    finish();
}

PURR_TEST(gate_full_match_checks_accounts_and_tells_the_displaced_player)
{
    begin((purr_net_conditions){.latency = 0.02});
    serve();
    const char *proofs[] = {"ok:anna", "ok:bert", "ok:carol", "ok:dan"};
    for (uint32_t i = 0; i < 4; i++) join(arrive(i, proofs[i]), 0);
    run(2);
    for (uint32_t i = 0; i < 4; i++) PURR_CHECK(in(&joiners[i]));
    const purr_client_status first = purr_client_status_of(joiners[0].client);

    joiner *extra = arrive(4, "ok:eva");
    join(extra, 0);
    run(1);
    PURR_CHECK(checks == 5 && purr_client_status_of(extra->client).reason == PURR_DISCONNECT_FULL);

    joiner *back = arrive(5, "ok:anna");
    join(back, 0);
    run(1);
    const purr_client_status gone = purr_client_status_of(joiners[0].client);
    PURR_CHECK(gone.state == PURR_SESSION_OFFLINE && gone.reason == PURR_DISCONNECT_KICKED);
    PURR_CHECK(strcmp(gone.message, "Your account joined this match from another connection.") == 0);
    PURR_CHECK(in(back) && purr_player_equal(purr_client_status_of(back->client).player, first.player));
    PURR_CHECK(((const purr_world *)purr_server_world(server))->State.joined == 4);
    finish();
}

PURR_TEST(gate_what_was_heard_lets_no_one_in)
{
    begin((purr_net_conditions){0});
    serve();
    joiner *a = arrive(0, "ok:anna");
    join(a, 0);
    run(2);
    PURR_CHECK(in(a));
    PURR_CHECK(((const purr_world *)purr_server_world(server))->State.joined == 1);
    const uint32_t before = checks, kept = heard.count < 64u ? heard.count : 64u;
    PURR_CHECK(kept < 64u || heard.count >= 64u);
    // Everything that machine said, again from its own address and from another's, and broken
    const purr_transport own = joiners[0].wire, other = purr_loopback_endpoint(net, 9);
    uint8_t data[64][PURR_NET_MTU];
    uint32_t size[64];
    memcpy(data, heard.data, sizeof data);
    memcpy(size, heard.size, sizeof size);
    uint32_t random = 1;
    for (uint32_t round = 0; round < 50; round++) {
        for (uint32_t i = 0; i < kept; i++) {
            uint8_t broken[PURR_NET_MTU];
            memcpy(broken, data[i], size[i]);
            random = random * 1664525u + 1013904223u;
            if (round && size[i]) broken[random % size[i]] ^= (uint8_t)(1u + (random >> 16) % 255u);
            const uint32_t n = round % 5u == 4u ? random % (size[i] + 1u) : size[i];
            other.send(other.self, purr_loopback_address(1), broken, n);
            if (n >= 4 && broken[0] == 0x50u) ((const tap *)own.self)->inner.send(((const tap *)own.self)->inner.self, purr_loopback_address(1), broken, n);
        }
        run(0.05);
    }
    PURR_CHECK(checks == before);
    PURR_CHECK(((const purr_world *)purr_server_world(server))->State.joined == 1);
    run(1);
    PURR_CHECK(in(a));
    other.close(other.self);
    finish();
}

PURR_TEST(gate_a_host_that_started_again_asks_again)
{
    begin((purr_net_conditions){.latency = 0.02});
    serve_matches();
    joiner *a = arrive(0, "ok:anna");
    request_match(a, 5);
    run(1);
    PURR_CHECK(purr_hosting_client_result(a->admission) == PURR_HOSTING_ACCEPTED && checks == 1);
    run(3);
    purr_hosting_destroy(host);
    purr_gate_destroy(door);
    door = purr_gate_create(purr_loopback_endpoint(net, 1), true, (purr_address){0}, now);
    serve_matches();
    purr_hosting_client *beside = purr_hosting_client_beside(a->admission, 1, 6, now);
    purr_hosting_client *first = a->admission;
    a->admission = beside;
    run(2);
    PURR_CHECK(checks == 2 && a->asked == 2);
    PURR_CHECK(purr_hosting_client_result(beside) == PURR_HOSTING_NOT_FOUND);
    purr_hosting_client_destroy(first);
    finish();
}

PURR_TEST(gate_a_host_of_matches_starts_none_for_a_player_it_denies)
{
    begin((purr_net_conditions){.latency = 0.03, .loss = 0.3});
    serve_matches();
    joiner *a = arrive(0, "ok:anna"), *b = arrive(1, "no");
    request_match(a, 5);
    request_match(b, 6);
    run(6);
    PURR_CHECK(purr_hosting_client_result(a->admission) == PURR_HOSTING_ACCEPTED);
    PURR_CHECK(purr_gate_denied(b->gate) && purr_hosting_match_count(host) == 1);
    const purr_client_desc d = {.game = &purr_game_api, .transport = purr_hosting_client_transport(a->admission),
        .server = purr_hosting_client_address(a->admission), .sample = sample, .lead = 2};
    a->client = purr_client_create(&d, now);
    run(2);
    PURR_CHECK(in(a));
    uint8_t identity[32], anna[32];
    purr_sha256_of("anna", 4, anna);
    PURR_CHECK(purr_hosting_player_identity(host, purr_hosting_client_match(a->admission),
                                            purr_client_status_of(a->client).player, identity));
    PURR_CHECK(memcmp(identity, anna, 32) == 0);
    finish();
}

static uint32_t flushed;

static void count_flush(void *self)
{
    (void)self;
    flushed++;
}

PURR_TEST(gate_and_a_host_of_matches_have_the_link_send_now)
{
    begin((purr_net_conditions){0});
    purr_transport link = purr_loopback_endpoint(net, 2);
    link.flush = count_flush;
    joiner *a = &joiners[0];
    a->gate = purr_gate_create(link, false, purr_loopback_address(1), now);
    request_match(a, 5);
    const purr_transport match = purr_hosting_client_transport(a->admission);
    match.flush(match.self); // Through the match's own, the gate's and then the link's
    PURR_CHECK(flushed == 1);
    finish();
}

// A player who leaves while its program still makes the proof, and a host who does while its own checks one: what comes
// of it is late, and goes nowhere
PURR_TEST(gate_an_answer_that_comes_after_the_match_was_left_goes_nowhere)
{
    begin((purr_net_conditions){.latency = 0.02});
    serve();
    joiner *a = arrive(0, "ok:anna"), *b = arrive(1, "ok:bert");
    a->silent = b->silent = true;
    join(a, 0);
    join(b, 0);
    run(0.3);
    PURR_REQUIRE(a->asked == 1 && b->asked == 1);
    purr_client_destroy(a->client); // The session is gone, the gate is the program's still
    purr_client_destroy(b->client);
    a->client = b->client = NULL;
    PURR_CHECK(!purr_gate_prove(a->gate, a->proof, a->size));
    purr_gate_fail(b->gate, "Steam isn't running.");
    run(0.3);
    PURR_CHECK(!purr_gate_denied(a->gate) && !purr_gate_denied(b->gate) && checks == 0);

    deaf = true;
    join(arrive(2, "ok:carol"), 0);
    join(arrive(3, "ok:dan"), 0);
    run(0.5);
    purr_gate_check check;
    PURR_REQUIRE(purr_gate_next(door, &check));
    purr_server_destroy(server);
    server = NULL;
    const uint64_t late = check.id;
    PURR_CHECK(!purr_gate_answer(door, late, "carol", 5, NULL));
    PURR_CHECK(!purr_gate_next(door, &check)); // The other's proof was whole too
    finish();

    // Nor is it another's in the next match
    begin((purr_net_conditions){.latency = 0.02});
    serve();
    deaf = true;
    join(arrive(0, "no"), 0);
    run(0.5);
    PURR_REQUIRE(purr_gate_next(door, &check));
    PURR_CHECK(!purr_gate_answer(door, late, "carol", 5, NULL));
    PURR_CHECK(purr_gate_answer(door, check.id, NULL, 0, "That ticket is no good: sign in again."));
    // ...and a no that came goes nowhere either, once the player left
    joiner *e = &joiners[0];
    run(0.5);
    PURR_CHECK(purr_gate_denied(e->gate));
    purr_client_destroy(e->client);
    e->client = NULL;
    PURR_CHECK(!purr_gate_denied(e->gate));
    finish();
}

PURR_TEST(gate_another_build_is_told_before_anyone_is_asked)
{
    begin((purr_net_conditions){.latency = 0.02});
    serve();
    static uint8_t changed[32];
    memcpy(changed, purr_game_api.simulation, sizeof changed);
    changed[0] ^= 1u;
    purr_game other = purr_game_api;
    other.simulation = changed;
    joiner *a = arrive(0, "ok:anna");
    const purr_client_desc d = {.game = &other, .transport = purr_gate_transport(a->gate),
        .server = purr_loopback_address(1), .sample = sample, .lead = 2};
    a->client = purr_client_create(&d, now);
    run(1);
    PURR_CHECK(purr_client_status_of(a->client).reason == PURR_DISCONNECT_WRONG_BUILD);
    PURR_CHECK(checks == 0 && a->asked == 0);
    finish();
}

PURR_TEST(gate_on_thirty_bad_networks)
{
    for (seed = 100; seed < 130; seed++) {
        const bool matches = seed % 2u;
        begin((purr_net_conditions){.latency = 0.04, .jitter = 0.05, .loss = 0.35});
        if (matches) serve_matches();
        else serve();
        joiner *a = arrive(0, "ok:anna"), *b = arrive(1, "no");
        memset(a->proof + a->size, ',', 2000);
        a->size += 2000;
        if (matches) request_match(a, 5);
        else join(a, 0);
        if (matches) request_match(b, 6);
        else join(b, 0);
        run(8);
        PURR_CHECK(matches ? purr_hosting_client_result(a->admission) == PURR_HOSTING_ACCEPTED : in(a));
        PURR_CHECK(purr_gate_denied(b->gate) && checks == 2);
        finish();
    }
    seed = 7;
}

// How long a join takes with the gate on it, printed: five trips there and back, where one without it is two
PURR_TEST(gate_what_a_join_waits)
{
    for (int gated = 0; gated < 2; gated++) {
        begin((purr_net_conditions){.latency = 0.05});
        if (gated) serve();
        else {
            const purr_server_desc d = {.game = &purr_game_api, .transports = {purr_gate_transport(door)}, .entropy = entropy};
            server = purr_server_create(&d, now);
        }
        joiner *a = arrive(0, "ok:anna");
        join(a, 0);
        const double from = now;
        while (!in(a) && now - from < 5) run(0.01);
        printf("    [measured] 100 ms there and back: in after %.0f ms%s\n", (now - from) * 1000.0, gated ? " with a proof" : "");
        PURR_CHECK(in(a) && now - from < 1.5);
        finish();
    }
}
