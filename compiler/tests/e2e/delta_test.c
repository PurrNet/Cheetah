#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Deltas (purr/delta.h): a world as what changed from a base, page by page.
// Whatever the base, a delta unpacked is the world it was made from, exactly,
// and a broken one or the wrong base is turned down.

static purr_world world;
static purr_world base;
static purr_world other;
static purr_world made;

// Whether two worlds hold the same: the same bytes (purr_world_pack, which
// leaves out where their pages are), and the same hash.
static bool same(const purr_world *a, const purr_world *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size);
    uint8_t *y = malloc(size);
    purr_world_pack(a, x, size);
    purr_world_pack(b, y, size);
    const bool equal = memcmp(x, y, size) == 0;
    free(x);
    free(y);
    return equal && purr_world_hash(a) == purr_world_hash(b);
}

static void ticks(purr_world *w, const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_player_joined(&world, purr_player_from_index(0));
}

static void finish(void)
{
    purr_world_free(&world);
    purr_world_free(&base);
    purr_world_free(&other);
    purr_world_free(&made);
}

static uint32_t whole_size(const purr_world *w)
{
    uint32_t size;
    free(purr_world_pack_delta(w, NULL, NULL, 0, &size));
    return size;
}

// The Main scene is slot 0, the ground the next 3000, then the movers.
// Moves mover `i` up by `dy`, as a world's own code wouldn't.
static void nudge(purr_world *w, const uint32_t i, const float dy)
{
    const purr_entity e = purr_entity_in_slot(&w->entities, 3001u + i);
    Mover m = purr_get_Mover(w, e);
    m.position.y += dy;
    purr_set_Mover(w, e, m);
}

PURR_TEST(delta_from_nothing_is_the_whole_world)
{
    start();
    ticks(&world, 5);
    uint32_t size;
    uint8_t *delta = purr_world_pack_delta(&world, NULL, NULL, 0, &size);
    PURR_CHECK(purr_world_unpack_delta(&made, NULL, delta, size));
    PURR_CHECK(same(&made, &world));
    PURR_CHECK(size < purr_world_pack(&world, NULL, 0)); // Runs of zeros pack small
    // ...and goes on the same
    ticks(&world, 30);
    ticks(&made, 30);
    PURR_CHECK(same(&made, &world));
    free(delta);
    finish();
}

PURR_TEST(delta_from_a_base_has_what_changed)
{
    start();
    ticks(&world, 5);
    purr_world_copy(&base, &world);
    ticks(&world, 1);
    uint32_t size;
    uint8_t *delta = purr_world_pack_delta(&world, &base, NULL, 0, &size);
    PURR_CHECK(size * 50u < whole_size(&world)); // A tick changes little of it
    PURR_CHECK(purr_world_unpack_delta(&made, &base, delta, size));
    PURR_CHECK(same(&made, &world));
    // What didn't change, it shares with the base: the first ground entities' slots
    PURR_CHECK(made.entities.page[0] == base.entities.page[0]);
    free(delta);
    finish();
}

PURR_TEST(delta_from_a_base_far_behind)
{
    start();
    purr_world_copy(&base, &world);
    ticks(&world, 300); // Sparks came and went, movers moved
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_player_left(&world, purr_player_from_index(0));
    ticks(&world, 7);
    uint32_t size;
    uint8_t *delta = purr_world_pack_delta(&world, &base, NULL, 0, &size);
    PURR_CHECK(size * 10u < whole_size(&world));
    PURR_CHECK(purr_world_unpack_delta(&made, &base, delta, size));
    PURR_CHECK(same(&made, &world));
    ticks(&world, 20);
    ticks(&made, 20);
    PURR_CHECK(same(&made, &world));
    PURR_CHECK(made.Field.pulses == world.Field.pulses && made.Field.pulses > 40); // Its task went on with it
    free(delta);
    finish();
}

PURR_TEST(delta_of_what_a_base_lacks)
{
    start();
    ticks(&world, 5);
    purr_world_copy(&base, &world);
    ticks(&world, 40);
    uint32_t hashes_size;
    uint8_t *hashes = purr_world_hash_pages(&world, &hashes_size);
    uint8_t lacks[512];
    const uint32_t lacks_size = purr_world_need_pages(&base, hashes, hashes_size, lacks, sizeof lacks);
    uint32_t size;
    uint8_t *delta = purr_world_pack_delta(&world, NULL, lacks, lacks_size, &size);
    PURR_CHECK(size * 10u < whole_size(&world));
    PURR_CHECK(purr_world_unpack_delta(&made, &base, delta, size));
    PURR_CHECK(same(&made, &world));
    free(delta);

    // Saying less than it lacks, when the list doesn't fit, it gets more
    const uint32_t cut = purr_world_need_pages(&base, hashes, hashes_size, lacks, 2);
    PURR_CHECK(cut <= 2u);
    uint32_t more;
    delta = purr_world_pack_delta(&world, NULL, lacks, cut, &more);
    PURR_CHECK(more > size);
    PURR_CHECK(purr_world_unpack_delta(&made, &base, delta, more));
    PURR_CHECK(same(&made, &world));
    free(delta);

    // A base that's the world lacks nothing
    purr_world_copy(&other, &world);
    const uint32_t none = purr_world_need_pages(&other, hashes, hashes_size, lacks, sizeof lacks);
    uint32_t least;
    delta = purr_world_pack_delta(&world, NULL, lacks, none, &least);
    PURR_CHECK(least < 300u);
    PURR_CHECK(purr_world_unpack_delta(&made, &other, delta, least));
    PURR_CHECK(same(&made, &world));
    free(delta);
    free(hashes);
    finish();
}

PURR_TEST(delta_needs_the_base_it_was_made_from)
{
    start();
    ticks(&world, 5);
    purr_world_copy(&base, &world);
    ticks(&world, 25);
    purr_world_copy(&other, &world);
    ticks(&world, 30);
    uint32_t size;
    uint8_t *delta = purr_world_pack_delta(&world, &base, NULL, 0, &size);
    PURR_CHECK(!purr_world_unpack_delta(&made, &other, delta, size));
    PURR_CHECK(purr_world_entity_count(&made) == 0); // Left zeroed
    PURR_CHECK(!purr_world_unpack_delta(&made, NULL, delta, size));
    free(delta);

    // What one base lacks, built on another, where it has something else
    uint32_t hashes_size;
    uint8_t *hashes = purr_world_hash_pages(&world, &hashes_size);
    uint8_t lacks[512];
    const uint32_t lacks_size = purr_world_need_pages(&base, hashes, hashes_size, lacks, sizeof lacks);
    delta = purr_world_pack_delta(&world, NULL, lacks, lacks_size, &size);
    const purr_entity ground_entity = purr_entity_in_slot(&other.entities, 1);
    Ground ground = purr_get_Ground(&other, ground_entity);
    ground.height += 1.0f;
    purr_set_Ground(&other, ground_entity, ground);
    PURR_CHECK(!purr_world_unpack_delta(&made, &other, delta, size));
    PURR_CHECK(purr_world_unpack_delta(&made, &base, delta, size));
    PURR_CHECK(same(&made, &world));
    free(delta);
    free(hashes);
    finish();
}

// splitmix64
static uint64_t next_random(uint64_t *state)
{
    uint64_t z = (*state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

// Bytes from another machine: cut short or changed, a delta is turned down,
// or makes the world it was made from, and nothing breaks.
static void break_bytes(const uint8_t *delta, const uint32_t size, const purr_world *from, const int rounds,
                        uint64_t seed)
{
    for (uint32_t cut = 0; cut < size; cut += 1u + cut / 8u) PURR_CHECK(!purr_world_unpack_delta(&made, from, delta, cut));
    uint8_t *broken = malloc(size);
    for (int i = 0; i < rounds; i++) {
        memcpy(broken, delta, size);
        const uint64_t r = next_random(&seed);
        broken[r % size] ^= (uint8_t)(1u + (r >> 32) % 255u);
        if (purr_world_unpack_delta(&made, from, broken, size)) PURR_CHECK(same(&made, &world));
    }
    free(broken);
}

PURR_TEST(delta_turns_down_broken_bytes)
{
    start();
    ticks(&world, 5);
    purr_world_copy(&base, &world);
    ticks(&world, 20);
    uint32_t size;
    uint8_t *delta = purr_world_pack_delta(&world, &base, NULL, 0, &size);
    break_bytes(delta, size, &base, 3000, 1);
    free(delta);
    delta = purr_world_pack_delta(&world, NULL, NULL, 0, &size);
    break_bytes(delta, size, NULL, 200, 2);
    free(delta);

    // Broken hashes: what it says it lacks may be wrong, and the world it
    // builds then is turned down
    uint32_t hashes_size;
    uint8_t *hashes = purr_world_hash_pages(&world, &hashes_size);
    uint64_t seed = 3;
    for (int i = 0; i < 1000; i++) {
        const uint64_t r = next_random(&seed);
        const uint32_t at = (uint32_t)(r % hashes_size);
        const uint8_t was = hashes[at];
        hashes[at] ^= (uint8_t)(1u + (r >> 32) % 255u);
        uint8_t lacks[512];
        const uint32_t n = purr_world_need_pages(&base, hashes, (uint32_t)(r >> 40) % 4u ? hashes_size : at, lacks, sizeof lacks);
        hashes[at] = was;
        delta = purr_world_pack_delta(&world, NULL, lacks, n, &size);
        if (purr_world_unpack_delta(&made, &base, delta, size)) PURR_CHECK(same(&made, &world));
        free(delta);
    }
    free(hashes);
    finish();
}

// ---------------------------------------------------------------------------
// Sessions send worlds as deltas. A player gets what its world lacks: its own,
// when it went wrong; its last one, coming back to a match that changed
// hands; or, joining, the match as it started, which it starts itself.

static purr_loopback *net;
static purr_server *server;
static purr_client *client;
static double now;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = (Controls){.push = purr_f2(tick % 50u == 0 ? 1.0f : 0.0f, 0.0f)};
}

static void serve(const purr_start *start, const purr_net_conditions conditions)
{
    now = 0.0;
    net = purr_loopback_create(5);
    purr_loopback_set_conditions(net, conditions);
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .start = start,
                                   .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    client = NULL;
}

static void join(void)
{
    client = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                                                    .transport = purr_loopback_endpoint(net, 2),
                                                    .server = purr_loopback_address(1),
                                                    .sample = sample,
                                                    .lead = 2},
                                now);
}

static void run(const double until)
{
    for (; now < until; now += 1.0 / 60.0) {
        purr_loopback_set_time(net, now);
        if (client) purr_client_update(client, now);
        purr_server_update(server, now);
    }
}

static void stop(void)
{
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(delta_a_player_whose_world_went_wrong_gets_what_it_lacks)
{
    serve(NULL, (purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05});
    join();
    run(2.0);
    const purr_client_status joined = purr_client_status_of(client);
    PURR_REQUIRE(joined.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(joined.world_bytes > 0);

    // Something went wrong on this machine: a mover is elsewhere
    nudge((purr_world *)purr_client_world(client), 3, 3.0f);
    run(5.0);
    const purr_client_status after = purr_client_status_of(client);
    PURR_CHECK(after.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(after.resyncs == 1 && after.world_resends == 0); // Once, for a world that differed, and right since: every tick's hash matched
    PURR_CHECK((after.world_bytes - joined.world_bytes) * 10u < whole_size(purr_server_world(server)));
    PURR_CHECK(after.verified_tick + 30u > purr_server_tick(server));
    stop();
}

// Starting a match calls no C here, so a machine joining one starts it too.
PURR_TEST(delta_a_player_joining_starts_the_match_itself)
{
    PURR_CHECK(purr_game_api.pure_start);
    const purr_start start = {.scene = -1}; // Main, as Session.Start says it
    serve(&start, (purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05});
    run(3.0); // Sparks came and went, movers moved
    join();
    run(6.0);
    const purr_client_status s = purr_client_status_of(client);
    PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
    PURR_CHECK(s.world_bytes > 0 && s.world_bytes * 10u < whole_size(purr_server_world(server)));    PURR_CHECK(s.verified_tick + 30u > purr_server_tick(server));
    stop();
}

PURR_TEST(delta_players_coming_back_to_a_match_that_changed_hands_get_what_they_lack)
{
    now = 0.0;
    net = purr_loopback_create(6);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02});
    purr_session *machines[3];
    for (int i = 0; i < 3; i++) machines[i] = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample});
    purr_session_start(machines[0], NULL, now);
    purr_session_open(machines[0], purr_loopback_endpoint(net, 1));
    purr_session_set_room(machines[0], "ABCDEF", "key1");
    purr_session_join(machines[1], purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    purr_session_join(machines[2], purr_loopback_endpoint(net, 3), purr_loopback_address(1), now);
    const double until = now + 2.0;
    for (; now < until; now += 1.0 / 60.0) {
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 3; i++) purr_session_update(machines[i], now);
    }
    PURR_REQUIRE(purr_session_status_of(machines[2]).client.state == PURR_SESSION_CONNECTED);
    const uint64_t whole = whole_size(purr_session_server_world(machines[0]));

    purr_session_leave(machines[0]);
    for (const double gone = now + 0.2; now < gone; now += 1.0 / 60.0) {
        purr_loopback_set_time(net, now);
        for (int i = 1; i < 3; i++) purr_session_update(machines[i], now);
    }
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(machines[1], code, key));
    PURR_REQUIRE(purr_session_migrating(machines[2], code, key));
    purr_session_take_over(machines[1], purr_loopback_endpoint(net, 4), now);
    purr_session_join(machines[2], purr_loopback_endpoint(net, 5), purr_loopback_address(4), now);
    for (const double back = now + 2.0; now < back; now += 1.0 / 60.0) {
        purr_loopback_set_time(net, now);
        for (int i = 1; i < 3; i++) purr_session_update(machines[i], now);
    }
    for (int i = 1; i < 3; i++) {
        const purr_client_status s = purr_session_status_of(machines[i]).client;
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
        if (i == 1) PURR_CHECK(s.world_bytes == 0); // The new host's player shares its server's world: nothing sent
        else PURR_CHECK(s.world_bytes > 0 && s.world_bytes * 10u < whole); // Its world had most of it
    }
    for (int i = 0; i < 3; i++) purr_session_destroy(machines[i]);
    purr_loopback_destroy(net);
}
