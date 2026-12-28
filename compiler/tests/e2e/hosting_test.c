#include "game.h"
#include "purr/hosting.h"
#include "purr_test.h"

#include <stdlib.h>
#include <string.h>

static purr_loopback *net;
static purr_hosting *host;
static purr_hosting_client *admissions[4];
static purr_client *clients[4];
static double now;
static uint64_t random_id;
static uint64_t pending;
static int authorizations;

static uint64_t entropy(void) { return ++random_id; }

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    *(Controls *)input = (Controls){.step = (int32_t)(uintptr_t)user};
}

static void begin(const bool anonymous, const purr_net_conditions conditions)
{
    now = 0;
    random_id = 1000;
    pending = 0;
    authorizations = 0;
    memset(admissions, 0, sizeof admissions);
    memset(clients, 0, sizeof clients);
    net = purr_loopback_create(42);
    purr_loopback_set_conditions(net, conditions);
    const purr_hosting_desc d = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1),
        .max_matches = 3, .max_connections = 8, .idle_seconds = 3, .entropy = entropy,
        .allow_anonymous_create = anonymous, .allow_anonymous_join = anonymous};
    host = purr_hosting_create(&d, now);
}

static void request_match(const int i, const uint64_t match)
{
    purr_hosting_client_desc d = {.transport = purr_loopback_endpoint(net, (uint32_t)i + 2u),
        .server = purr_loopback_address(1), .match = match, .nonce = 100u + (uint64_t)i};
    memcpy(d.simulation, purr_game_api.simulation, 32);
    admissions[i] = purr_hosting_client_create(&d, now);
}

static void run(const double seconds)
{
    const double until = now + seconds;
    while (now < until) {
        now += 0.01;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 4; i++) {
            if (admissions[i]) purr_hosting_client_update(admissions[i], now);
            if (clients[i]) purr_client_update(clients[i], now);
        }
        purr_hosting_update(host, now);
    }
}

static void join_match(const int i, const int step)
{
    const purr_client_desc d = {.game = &purr_game_api, .transport = purr_hosting_client_transport(admissions[i]),
        .server = purr_hosting_client_address(admissions[i]), .sample = sample, .user = (void *)(uintptr_t)step, .lead = 2};
    clients[i] = purr_client_create(&d, now);
}

static void finish(void)
{
    for (int i = 0; i < 4; i++) {
        purr_client_destroy(clients[i]);
        purr_hosting_client_destroy(admissions[i]);
    }
    purr_hosting_destroy(host);
    purr_loopback_destroy(net);
}

PURR_TEST(hosting_matches_are_isolated_and_keep_clients_in_sync)
{
    begin(true, (purr_net_conditions){.latency = 0.02, .jitter = 0.02, .loss = 0.15});
    PURR_CHECK(host != NULL);
    request_match(0, 0);
    request_match(1, 0);
    run(1);
    PURR_CHECK(purr_hosting_client_result(admissions[0]) == PURR_HOSTING_ACCEPTED);
    PURR_CHECK(purr_hosting_client_result(admissions[1]) == PURR_HOSTING_ACCEPTED);
    const uint64_t a = purr_hosting_client_match(admissions[0]), b = purr_hosting_client_match(admissions[1]);
    PURR_CHECK(a && b && a != b);
    PURR_CHECK(purr_hosting_match_count(host) == 2);
    uint32_t slot = 0;
    const uint64_t first = purr_hosting_next_match(host, &slot);
    const uint64_t second = purr_hosting_next_match(host, &slot);
    PURR_CHECK((first == a && second == b) || (first == b && second == a));
    PURR_CHECK(!purr_hosting_next_match(host, &slot));
    join_match(0, 2);
    join_match(1, 7);
    request_match(2, a);
    run(1);
    PURR_CHECK(purr_hosting_client_result(admissions[2]) == PURR_HOSTING_ACCEPTED);
    join_match(2, 0);
    run(4);
    const purr_world *wa = purr_hosting_world(host, a), *wb = purr_hosting_world(host, b);
    PURR_CHECK(wa && wb && wa != wb);
    PURR_CHECK(wa->State.joined == 2);
    PURR_CHECK(wb->State.joined == 1);
    PURR_CHECK(wb->State.total > wa->State.total);
    for (int i = 0; i < 3; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
    }
    const int32_t before = wb->State.ticks;
    PURR_CHECK(purr_hosting_stop(host, a));
    PURR_CHECK(!purr_hosting_world(host, a));
    run(0.5);
    PURR_CHECK(((const purr_world *)purr_hosting_world(host, b))->State.ticks > before);
    PURR_CHECK(purr_hosting_match_count(host) == 1);
    slot = 0;
    PURR_CHECK(purr_hosting_next_match(host, &slot) == b);
    PURR_CHECK(!purr_hosting_next_match(host, &slot));
    finish();
}

// Everyone who asks for a match plays in the one the first of them had made (one_match), and in the next once it's over
PURR_TEST(hosting_one_match_is_everyones)
{
    begin(true, (purr_net_conditions){.latency = 0.02});
    purr_hosting_destroy(host);
    const purr_hosting_desc d = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1), .one_match = true,
        .max_matches = 3, .max_connections = 8, .idle_seconds = 3, .entropy = entropy,
        .allow_anonymous_create = true, .allow_anonymous_join = true};
    host = purr_hosting_create(&d, now);
    PURR_REQUIRE(host != NULL);
    for (int i = 0; i < 3; i++) request_match(i, 0); // At once, and each asks for a new one
    run(1);
    const uint64_t first = purr_hosting_client_match(admissions[0]);
    PURR_CHECK(first && purr_hosting_client_match(admissions[1]) == first && purr_hosting_client_match(admissions[2]) == first);
    PURR_CHECK(purr_hosting_match_count(host) == 1);
    PURR_CHECK(purr_hosting_stop(host, first));
    run(0.5);
    request_match(3, 0);
    run(1);
    const uint64_t next = purr_hosting_client_match(admissions[3]);
    PURR_CHECK(next && next != first && purr_hosting_match_count(host) == 1);
    finish();
}

PURR_TEST(hosting_creation_is_idempotent_bounded_and_expires_empty_matches)
{
    begin(true, (purr_net_conditions){.loss = 0.5});
    request_match(0, 0);
    run(2);
    PURR_CHECK(purr_hosting_client_result(admissions[0]) == PURR_HOSTING_ACCEPTED);
    PURR_CHECK(purr_hosting_match_count(host) == 1);
    run(4);
    PURR_CHECK(purr_hosting_match_count(host) == 0);
    PURR_CHECK(!purr_hosting_stop(host, purr_hosting_client_match(admissions[0])));
    finish();

    begin(false, (purr_net_conditions){0});
    request_match(0, 0);
    run(0.5);
    PURR_CHECK(purr_hosting_client_result(admissions[0]) == PURR_HOSTING_DENIED);
    PURR_CHECK(purr_hosting_match_count(host) == 0);
    finish();

    begin(true, (purr_net_conditions){0});
    for (int i = 0; i < 4; i++) request_match(i, 0);
    run(0.5);
    PURR_CHECK(purr_hosting_match_count(host) == 3);
    PURR_CHECK(purr_hosting_client_result(admissions[3]) == PURR_HOSTING_FULL);
    finish();
}

static purr_hosting_result authorize(void *user, const purr_hosting_request *request, purr_hosting_grant *grant)
{
    (void)user;
    (void)grant;
    authorizations++;
    pending = request->request;
    return PURR_HOSTING_PENDING;
}

PURR_TEST(hosting_authentication_is_async_fail_closed_and_outside_worlds)
{
    begin(false, (purr_net_conditions){0});
    purr_hosting_destroy(host);
    const purr_hosting_desc d = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1),
        .entropy = entropy, .authorize = authorize};
    host = purr_hosting_create(&d, now);
    request_match(0, 0);
    run(1);
    PURR_CHECK(pending != 0);
    PURR_CHECK(authorizations == 1);
    PURR_CHECK(purr_hosting_match_count(host) == 0);
    PURR_CHECK(purr_hosting_client_result(admissions[0]) == PURR_HOSTING_PENDING);
    const purr_hosting_grant grant = {.identity = {1, 2, 3}};
    PURR_CHECK(purr_hosting_resolve(host, pending, PURR_HOSTING_ACCEPTED, &grant));
    PURR_CHECK(!purr_hosting_resolve(host, pending, PURR_HOSTING_ACCEPTED, &grant));
    run(0.5);
    PURR_CHECK(purr_hosting_client_result(admissions[0]) == PURR_HOSTING_ACCEPTED);
    join_match(0, 3);
    run(1);
    PURR_CHECK(purr_client_status_of(clients[0]).state == PURR_SESSION_CONNECTED);
    request_match(1, purr_hosting_client_match(admissions[0]));
    run(0.5);
    PURR_CHECK(purr_hosting_resolve(host, pending, PURR_HOSTING_DENIED, NULL));
    run(0.5);
    PURR_CHECK(purr_hosting_client_result(admissions[1]) == PURR_HOSTING_DENIED);
    PURR_CHECK(((const purr_world *)purr_hosting_world(host, purr_hosting_client_match(admissions[0])))->State.joined == 1);
    finish();
}

PURR_TEST(hosting_authenticated_reconnect_cannot_take_another_accounts_slot)
{
    begin(false, (purr_net_conditions){0});
    purr_hosting_destroy(host);
    const purr_hosting_desc d = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1),
        .entropy = entropy, .authorize = authorize};
    host = purr_hosting_create(&d, now);
    const purr_hosting_grant a = {.identity = {11}}, b = {.identity = {22}};
    request_match(0, 0);
    run(0.1);
    PURR_CHECK(purr_hosting_resolve(host, pending, PURR_HOSTING_ACCEPTED, &a));
    run(0.1);
    join_match(0, 2);
    run(0.5);
    const purr_client_status original = purr_client_status_of(clients[0]);
    PURR_CHECK(original.state == PURR_SESSION_CONNECTED && original.cookie != 0);
    const uint64_t match = purr_hosting_client_match(admissions[0]);
    request_match(1, match);
    run(0.1);
    PURR_CHECK(purr_hosting_resolve(host, pending, PURR_HOSTING_ACCEPTED, &b));
    run(0.1);
    const purr_client_desc stolen = {.game = &purr_game_api, .transport = purr_hosting_client_transport(admissions[1]),
        .server = purr_hosting_client_address(admissions[1]), .cookie = original.cookie};
    clients[1] = purr_client_create(&stolen, now);
    run(0.5);
    const purr_client_status denied = purr_client_status_of(clients[1]);
    PURR_CHECK(denied.state == PURR_SESSION_OFFLINE && denied.reason == PURR_DISCONNECT_DENIED);
    PURR_CHECK(denied.message[0] && strcmp(denied.message, purr_disconnect_sentence(PURR_DISCONNECT_DENIED)) == 0);
    PURR_CHECK(purr_client_status_of(clients[0]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(((const purr_world *)purr_hosting_world(host, match))->State.joined == 1);
    request_match(2, match);
    run(0.1);
    PURR_CHECK(purr_hosting_resolve(host, pending, PURR_HOSTING_ACCEPTED, &a));
    run(0.1);
    join_match(2, 2); // Same authenticated identity can resume without a cookie.
    run(0.5);
    PURR_CHECK(purr_client_status_of(clients[2]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_player_equal(purr_client_status_of(clients[2]).player, original.player));
    PURR_CHECK(((const purr_world *)purr_hosting_world(host, match))->State.joined == 1);
    finish();
}

PURR_TEST(hosting_credentials_require_transport_protection_and_requests_are_bounded)
{
    begin(false, (purr_net_conditions){0});
    purr_hosting_destroy(host);
    const purr_hosting_desc hd = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1),
        .entropy = entropy, .authorize = authorize};
    host = purr_hosting_create(&hd, now);
    const uint8_t token[] = {1, 2, 3};
    purr_hosting_client_desc d = {.transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .nonce = 123, .credential = token, .credential_size = sizeof token};
    memcpy(d.simulation, purr_game_api.simulation, 32);
    PURR_CHECK(!purr_hosting_client_create(&d, now));
    d.secure = true; // Even a lying client cannot bypass the host's transport check.
    admissions[0] = purr_hosting_client_create(&d, now);
    run(0.1);
    PURR_CHECK(purr_hosting_client_result(admissions[0]) == PURR_HOSTING_DENIED);
    PURR_CHECK(authorizations == 0);
    PURR_CHECK(purr_hosting_match_count(host) == 0);
    purr_transport raw = purr_loopback_endpoint(net, 3);
    uint8_t bytes[80] = {0};
    purr_writer w = {.data = bytes, .capacity = sizeof bytes};
    purr_write_u32(&w, UINT32_C(0x48534454));
    purr_write_u8(&w, 2);
    purr_write_u8(&w, 1);
    purr_write_u16(&w, 0);
    purr_write_u64(&w, 456);
    purr_write_u64(&w, 0);
    purr_write_bytes(&w, purr_game_api.simulation, 32);
    purr_write_u16(&w, UINT16_MAX);
    purr_write_u16(&w, UINT16_MAX);
    for (uint32_t n = 0; n <= w.size; n++) raw.send(raw.self, purr_loopback_address(1), bytes, n);
    run(0.1);
    PURR_CHECK(purr_hosting_match_count(host) == 0);
    raw.close(raw.self);
    finish();
}

// A hosted match's datagrams go in the envelope's, each as long as a network that says nothing carries. A network
// that says it carries less would lose the longest of them every time, with nothing to say why the match stands
// still: neither a host nor an admission is made on one, and one that says nothing, or the whole, is as before.
PURR_TEST(hosting_is_refused_on_a_network_that_says_it_carries_less_than_the_envelope_needs)
{
    begin(true, (purr_net_conditions){0});
    purr_hosting_desc hd = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 5),
        .entropy = entropy, .allow_anonymous_create = true, .allow_anonymous_join = true};
    purr_hosting_client_desc cd = {.transport = purr_loopback_endpoint(net, 6), .server = purr_loopback_address(1),
        .nonce = 321};
    memcpy(cd.simulation, purr_game_api.simulation, 32);
    const uint32_t less[] = {PURR_NET_MTU - 1u, 1023u, PURR_NET_MTU_LEAST};
    for (uint32_t i = 0; i < sizeof less / sizeof less[0]; i++) {
        hd.transport.datagram = cd.transport.datagram = less[i];
        PURR_CHECK(!purr_hosting_create(&hd, now));
        PURR_CHECK(!purr_hosting_client_create(&cd, now));
    }
    const uint32_t whole[] = {0u, PURR_NET_MTU, 9000u};
    for (uint32_t i = 0; i < sizeof whole / sizeof whole[0]; i++) {
        hd.transport.datagram = cd.transport.datagram = whole[i];
        purr_hosting *made = purr_hosting_create(&hd, now);
        PURR_CHECK(made != NULL);
        if (made) purr_hosting_destroy(made); // Closes its transport, which a loopback's endpoint takes any number of times
        hd.transport = purr_loopback_endpoint(net, 5);
        purr_hosting_client *admission = purr_hosting_client_create(&cd, now);
        PURR_CHECK(admission != NULL);
        if (admission) purr_hosting_client_destroy(admission);
        cd.transport = purr_loopback_endpoint(net, 6);
    }
    finish();
}

// A host that records (purr_hosting_desc.record_begin): each match's starting world, then every tick's record, which
// run again here as they come and give the match's world, and its end once, where the match stops or the host does.
typedef struct recorded {
    uint64_t match;
    void *world; // The match's, made again from what the host gave
    uint32_t first, ticks, ended;
    bool differs;
} recorded;
static recorded kept[4];
static uint32_t kept_count;

static void *record_begin(void *user, const uint64_t match, const void *world, const uint32_t tick, const uint32_t tick_rate)
{
    PURR_CHECK(user == kept && tick_rate == 120u); // The host's own, over the game's
    if (kept_count == 4u) return NULL;
    recorded *r = &kept[kept_count++];
    *r = (recorded){.match = match, .first = tick, .world = calloc(1, purr_game_api.world_size)};
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.pack_delta(world, NULL, NULL, 0, false, &size);
    if (!r->world || !bytes || !purr_game_api.unpack_delta(r->world, NULL, bytes, size)) r->differs = true;
    free(bytes);
    return r;
}

static void record_tick(void *user, void *recording, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    recorded *r = recording;
    uint32_t said = 0;
    if (user != kept || !r || r->ended || !purr_replay_tick(record, size, &said) || said != tick || tick != r->first + r->ticks
        || !purr_replay(&purr_game_api, r->world, record, size, NULL)) {
        if (r) r->differs = true;
        return;
    }
    r->ticks++;
}

static void record_end(void *user, void *recording)
{
    recorded *r = recording;
    PURR_CHECK(user == kept);
    if (r) r->ended++;
}

PURR_TEST(hosting_records_each_match_from_its_start_to_its_end)
{
    begin(true, (purr_net_conditions){.latency = 0.02, .jitter = 0.02, .loss = 0.15});
    purr_hosting_destroy(host);
    memset(kept, 0, sizeof kept);
    kept_count = 0;
    const purr_hosting_desc d = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1),
        .max_matches = 3, .max_connections = 8, .idle_seconds = 3, .entropy = entropy, .tick_rate = 120,
        .allow_anonymous_create = true, .allow_anonymous_join = true,
        .record_user = kept, .record_begin = record_begin, .record_tick = record_tick, .record_end = record_end};
    host = purr_hosting_create(&d, now);
    PURR_REQUIRE(host != NULL);
    request_match(0, 0);
    request_match(1, 0);
    run(1);
    const uint64_t a = purr_hosting_client_match(admissions[0]), b = purr_hosting_client_match(admissions[1]);
    PURR_REQUIRE(a && b && a != b && kept_count == 2u);
    join_match(0, 2);
    join_match(1, 7);
    request_match(2, a);
    run(1);
    join_match(2, 5);
    run(4);
    recorded *ra = kept[0].match == a ? &kept[0] : &kept[1], *rb = kept[0].match == a ? &kept[1] : &kept[0];
    PURR_CHECK(ra->match == a && rb->match == b && ra->first == 0u && rb->first == 0u);
    const purr_world *wa = purr_hosting_world(host, a), *wb = purr_hosting_world(host, b);
    PURR_REQUIRE(wa && wb);
    // Every tick so far, joins, lossy input and all: the worlds made again are the matches'
    PURR_CHECK(!ra->differs && ra->ticks > 200u && (int32_t)ra->ticks == wa->State.ticks);
    PURR_CHECK(!rb->differs && rb->ticks > 200u && (int32_t)rb->ticks == wb->State.ticks);
    PURR_CHECK(((const purr_world *)ra->world)->State.joined == 2 && ((const purr_world *)ra->world)->State.total > 0);
    PURR_CHECK(purr_game_api.hash_world(ra->world) == purr_game_api.hash_world(wa));
    PURR_CHECK(purr_game_api.hash_world(rb->world) == purr_game_api.hash_world(wb));
    // A match stopped ends its recording, once, and the other's goes on to the host's end
    PURR_CHECK(purr_hosting_stop(host, a));
    PURR_CHECK(ra->ended == 1u && rb->ended == 0u);
    const uint32_t before = rb->ticks;
    run(0.5);
    PURR_CHECK(rb->ticks > before && !rb->differs);
    PURR_CHECK(purr_game_api.hash_world(rb->world) == purr_game_api.hash_world(purr_hosting_world(host, b)));
    finish();
    PURR_CHECK(ra->ended == 1u && rb->ended == 1u);
    for (uint32_t i = 0; i < kept_count; i++) {
        if (purr_game_api.free_world) purr_game_api.free_world(kept[i].world);
        free(kept[i].world);
    }
}
