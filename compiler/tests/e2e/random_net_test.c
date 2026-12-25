#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Random numbers in a match on a network, in made-up time: a server and
// players on a loopback network with latency. The match's seed is the
// server's to pick, from the entropy its host gives it; every player has it
// with the world. Clients predict, roll wrong when another player's input
// isn't what they guessed, and run those ticks again: they end with the
// server's generators, tick for tick.

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[3];
static int who[3] = {0, 1, 2};
static double now;

// What the server's world was after each tick, to hold the clients' against
#define TICKS 2048u
static uint64_t server_hash[TICKS];
static int64_t server_table[TICKS];
static uint32_t server_ticks;
static uint32_t checked; // Times a client's verified world was held against the server's

// What a system would give a host that asks for random bits: other ones each time
static uint64_t entropy_calls;
static uint64_t entropy(void)
{
    entropy_calls++;
    return 0x9E3779B97F4A7C15ull * entropy_calls + 0x1234567ull;
}

// Each player rolls in bursts of its own, and bets what the tick says: the
// others can't guess when a burst starts or ends.
static void sample(void *user, const uint32_t tick, void *input)
{
    const int player = *(const int *)user;
    Controls *c = input;
    *c = (Controls){0};
    c->roll = ((tick + (uint32_t)player * 5u) / (7u + (uint32_t)player * 4u)) % 2u == 0u;
    c->bet = (int32_t)((tick / 3u) % 50u);
}

static void start(const purr_net_conditions conditions, uint64_t (*bits)(void))
{
    now = 0.0;
    net = purr_loopback_create(4242);
    purr_loopback_set_conditions(net, conditions);
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)},
                                   .entropy = bits};
    server = purr_server_create(&desc, now);
    memset(clients, 0, sizeof clients);
    memset(server_hash, 0, sizeof server_hash);
    server_ticks = 0;
    checked = 0;
}

static purr_client *join(const int number)
{
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[number],
        .lead = 2,
    };
    clients[number] = purr_client_create(&desc, now);
    return clients[number];
}

// Each client's verified world is the server's at that tick: its hash, and the
// table's generator, which every roll of every player stepped.
static void check_verified(void)
{
    for (int i = 0; i < 3; i++) {
        if (!clients[i]) continue;
        const purr_client_status s = purr_client_status_of(clients[i]);
        const purr_world *verified = purr_client_verified_world(clients[i]);
        if (s.state != PURR_SESSION_CONNECTED || !verified || s.verified_tick >= TICKS || !server_hash[s.verified_tick]) continue;
        PURR_CHECK(purr_world_hash(verified) == server_hash[s.verified_tick]);
        PURR_CHECK(verified->Table.random.state == server_table[s.verified_tick]);
        checked++;
    }
}

// Runs everything until `until`, in frames of 11 and 22 milliseconds.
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
        const uint32_t tick = purr_server_tick(server);
        if (tick < TICKS && tick != server_ticks) { // Updates this short run a tick at most
            const purr_world *w = purr_server_world(server);
            server_hash[tick] = purr_world_hash(w);
            server_table[tick] = w->Table.random.state;
            server_ticks = tick;
        }
        check_verified();
    }
}

static void finish(void)
{
    for (int i = 0; i < 3; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(random_net_clients_end_with_the_servers_generators)
{
    start((purr_net_conditions){.latency = 0.05, .jitter = 0.01}, entropy);
    const purr_world *match = purr_server_world(server);
    const int32_t seed = match->Time.seed;
    PURR_CHECK(seed != 0 && match->Table.seed == seed);
    join(0);
    join(1);
    run(6.0);
    join(2); // Into a match that's been rolling for a while
    run(12.0);

    uint32_t again = 0;
    for (int i = 0; i < 3; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
        PURR_CHECK(s.verified_tick + 30u > purr_server_tick(server));
        again += s.again_ticks;
        // The seed came with the world: nobody sent it, and everybody has it
        const purr_world *theirs = purr_client_verified_world(clients[i]);
        PURR_REQUIRE(theirs != NULL);
        PURR_CHECK(theirs->Time.seed == seed && theirs->Table.seed == seed);
    }
    printf("    the clients ran %u predicted ticks again; their verified worlds were held against the server's %u times\n",
           (unsigned)again, (unsigned)checked);
    PURR_CHECK(again > 100u); // They did guess wrong, and rolled wrong for it
    PURR_CHECK(checked > 1000u);

    // The match rolled: the fighters, the table, and the crates they spawned
    match = purr_server_world(server);
    int fighters = 0;
    int crates = 0;
    for (uint32_t i = 0; i < match->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&match->entities, i);
        if (purr_has_Fighter(match, e)) {
            const Fighter f = purr_get_Fighter(match, e);
            PURR_CHECK(f.rolls > 50 && f.total >= f.rolls && f.total <= f.rolls * 6);
            fighters++;
        }
        if (purr_has_Crate(match, e)) {
            PURR_CHECK(purr_get_Crate(match, e).random.state != 0);
            crates++;
        }
    }
    PURR_CHECK(fighters == 3 && match->Table.crates > 10 && crates > 0 && match->Table.pot > 0);
    finish();
}

// A player joining a match with a seed starts the match itself, with the seed
// the server tells it, to have a world to build the server's from: the 20,000
// stones' generators come out the same, so the server only sends what changed
// since the start. With another seed, it would lack every one of them.
PURR_TEST(random_net_a_joiner_starts_the_match_with_its_seed)
{
    start((purr_net_conditions){.latency = 0.02}, entropy);
    PURR_CHECK(purr_game_api.pure_start && purr_game_api.seeded);
    const uint32_t whole = purr_world_pack(purr_server_world(server), NULL, 0);
    join(0);
    run(4.0);
    const purr_client_status s = purr_client_status_of(clients[0]);
    PURR_REQUIRE(s.state == PURR_SESSION_CONNECTED);
    printf("    the world is %u bytes; the player was sent %u\n", (unsigned)whole, (unsigned)s.world_bytes);
    PURR_CHECK(whole > 300000u);
    PURR_CHECK(s.world_bytes < 16000u); // The stones' generators alone are 160,000 bytes no seed but theirs gives
    PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
    const purr_world *theirs = purr_client_verified_world(clients[0]);
    PURR_REQUIRE(theirs != NULL);
    PURR_CHECK(theirs->Time.seed == ((const purr_world *)purr_server_world(server))->Time.seed);
    finish();
}

// A server whose host gives it entropy picks another seed for each match; one
// that's given none starts every match with seed 0, so a run repeats.
PURR_TEST(random_net_entropy_makes_matches_differ)
{
    int32_t seeds[3];
    uint64_t hashes[3];
    for (int i = 0; i < 3; i++) {
        start((purr_net_conditions){0}, entropy);
        const purr_world *w = purr_server_world(server);
        seeds[i] = w->Time.seed;
        hashes[i] = purr_world_hash(w);
        PURR_CHECK(seeds[i] > 0);
        finish();
    }
    PURR_CHECK(seeds[0] != seeds[1] && seeds[1] != seeds[2] && seeds[0] != seeds[2]);
    PURR_CHECK(hashes[0] != hashes[1] && hashes[1] != hashes[2] && hashes[0] != hashes[2]);

    uint64_t plain[2];
    for (int i = 0; i < 2; i++) {
        start((purr_net_conditions){.latency = 0.03}, NULL);
        PURR_CHECK(((const purr_world *)purr_server_world(server))->Time.seed == 0);
        join(0);
        join(1);
        run(3.0);
        plain[i] = purr_world_hash(purr_server_world(server));
        finish();
    }
    PURR_CHECK(plain[0] == plain[1]);
}

// A session, which a host program uses: each match it starts gets a seed from
// the entropy its desc has, and its own player has it.
PURR_TEST(random_net_a_session_seeds_each_match)
{
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample,
                                                               .user = &who[0], .entropy = entropy});
    double t = 0.0;
    int32_t seeds[2];
    for (int match = 0; match < 2; match++) {
        purr_session_start(s, NULL, t);
        for (int frame = 0; frame < 60; frame++) {
            t += 1.0 / 60.0;
            purr_session_update(s, t);
        }
        const purr_world *w = purr_session_world(s);
        const purr_world *theirs = purr_session_server_world(s);
        PURR_REQUIRE(w != NULL && theirs != NULL);
        seeds[match] = theirs->Time.seed;
        PURR_CHECK(seeds[match] > 0 && w->Time.seed == seeds[match]);
    }
    PURR_CHECK(seeds[0] != seeds[1]);
    purr_session_destroy(s);

    // With no entropy to ask, a session's matches start with seed 0
    purr_session *plain = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample,
                                                                   .user = &who[0]});
    purr_session_start(plain, NULL, 0.0);
    purr_session_update(plain, 0.1);
    const purr_world *w = purr_session_server_world(plain);
    PURR_REQUIRE(w != NULL);
    PURR_CHECK(w->Time.seed == 0);
    purr_session_destroy(plain);

    // ...or with the seed its desc picked, every match, without its top bit
    const uint32_t asked[2] = {123456789u, 0x80000007u};
    for (int i = 0; i < 2; i++) {
        purr_session *picked = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample,
                                                                        .user = &who[0], .seed = asked[i]});
        t = 0.0;
        for (int match = 0; match < 2; match++) {
            purr_session_start(picked, NULL, t);
            for (int frame = 0; frame < 60; frame++) {
                t += 1.0 / 60.0;
                purr_session_update(picked, t);
            }
            const purr_world *theirs = purr_session_server_world(picked);
            const purr_world *mine = purr_session_world(picked);
            PURR_REQUIRE(theirs != NULL && mine != NULL);
            PURR_CHECK(theirs->Time.seed == (int32_t)(asked[i] & 0x7FFFFFFFu) && mine->Time.seed == theirs->Time.seed);
        }
        purr_session_destroy(picked);
    }

    // Entropy goes over a seed: a host that has both asked for the system's
    purr_session *both = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample,
                                                                  .user = &who[0], .entropy = entropy, .seed = 7u});
    purr_session_start(both, NULL, 0.0);
    purr_session_update(both, 0.1);
    w = purr_session_server_world(both);
    PURR_REQUIRE(w != NULL);
    PURR_CHECK(w->Time.seed != 7 && w->Time.seed > 0);
    purr_session_destroy(both);
}
