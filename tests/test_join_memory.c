#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/delta.h"
#include "purr/entity.h"
#include "purr/heap.h"
#include "purr/network.h"
#include "purr/page.h"
#include "purr/session.h"
#include "purr/table.h"
#include "purr_test.h"

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#include <sanitizer/allocator_interface.h>
#define JM_ASAN 1
#endif
#endif

// The memory a world another machine sent may take: what comes in is kept as it comes, whatever size the server says
// it will be, and one that takes more than a match may have here (purr_memory_world_most) ends the join with a
// message, where an allocation that finds no memory would end the program.

// ---------------------------------------------------------------------------
// A match with a world of 3 MB, most of it noise

#define JM_REST (3u << 20)

typedef struct jm_world {
    uint32_t ticks, joined;
    uint8_t rest[JM_REST];
} jm_world;

static uint64_t jm_takes; // What loading a world asks for, over its own bytes

static void jm_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt; (void)start; (void)seed;
    jm_world *w = world;
    memset(w, 0, sizeof *w);
    uint32_t x = 2463534242u;
    for (uint32_t i = 0; i < JM_REST; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        w->rest[i] = (uint8_t)x;
    }
}

static void jm_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    jm_world *w = world;
    w->rest[w->ticks++ * 7919u % JM_REST] ^= 0x5Au;
}

static void jm_copy(void *to, const void *from) { memcpy(to, from, sizeof(jm_world)); }
static uint64_t jm_hash(const void *world) { return purr_hash(world, sizeof(jm_world)); }

static uint32_t jm_pack(const void *world, uint8_t *out, uint32_t capacity)
{
    if (out && capacity >= sizeof(jm_world)) memcpy(out, world, sizeof(jm_world));
    return (uint32_t)sizeof(jm_world);
}

static bool jm_unpack(void *world, const uint8_t *data, uint32_t size)
{
    if (size != sizeof(jm_world)) return false;
    memcpy(world, data, size);
    return true;
}

static uint8_t *jm_pack_delta(const void *world, const void *base, const uint8_t *need, uint32_t need_size, bool assets,
                              uint32_t *size)
{
    (void)base; (void)need; (void)need_size; (void)assets;
    *size = (uint32_t)sizeof(jm_world);
    uint8_t *data = malloc(*size);
    if (data) memcpy(data, world, *size);
    return data;
}

static bool jm_unpack_delta(void *world, const void *base, const uint8_t *data, uint32_t size)
{
    (void)base;
    return purr_budget_take(sizeof(jm_world) + jm_takes) && jm_unpack(world, data, size);
}

static void jm_joined(void *world, purr_player_id player) { (void)player; ((jm_world *)world)->joined++; }
static void jm_left(void *world, purr_player_id player) { (void)world; (void)player; }
static bool jm_read(const uint8_t *data, uint32_t size, void *input)
{
    if (size != 1u) return false;
    memcpy(input, data, 1);
    return true;
}
static bool jm_read_delta(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    (void)previous;
    return jm_read(data, size, input);
}
static uint32_t jm_write(const void *input, uint8_t *data, uint32_t capacity)
{
    if (!capacity) return 0;
    memcpy(data, input, 1);
    return 1;
}
static void jm_set(void *world, purr_player_id player, const void *input) { (void)world; (void)player; (void)input; }
static void jm_set_server(void *world, const void *input) { (void)world; (void)input; }
static void jm_get(const void *world, uint32_t slot, void *input) { (void)world; (void)slot; memset(input, 0, 1); }
static void jm_sample(void *user, uint32_t tick, void *input) { (void)user; (void)tick; memset(input, 0, 1); }

static const purr_game jm_game = {
    .hash = 0x10AD, .world_size = sizeof(jm_world), .max_players = 2,
    .input_size = 1, .max_input_bytes = 1,
    .start = jm_start, .tick = jm_tick, .copy_world = jm_copy, .hash_world = jm_hash,
    .pack_world = jm_pack, .unpack_world = jm_unpack, .pack_delta = jm_pack_delta, .unpack_delta = jm_unpack_delta,
    .player_joined = jm_joined, .player_left = jm_left,
    .read_input = jm_read, .read_input_delta = jm_read_delta, .write_input = jm_write,
    .world_input = jm_get, .set_input = jm_set, .set_server_input = jm_set_server,
};

typedef struct jm_match {
    purr_loopback *net;
    purr_session *host, *joiner;
    double now;
    char message[PURR_MESSAGE_BYTES];
    purr_disconnect_reason reason;
    uint32_t disconnected, checked, differed;
    uint64_t hashes[256];
    uint32_t hashed[256];
} jm_match;

static void jm_open(jm_match *m, const purr_net_conditions conditions)
{
    memset(m, 0, sizeof *m);
    m->net = purr_loopback_create(4711);
    purr_loopback_set_conditions(m->net, conditions);
    const purr_session_desc desc = {.game = &jm_game, .sample = jm_sample};
    m->host = purr_session_create(&desc);
    m->joiner = purr_session_create(&desc);
    purr_session_start(m->host, NULL, 0);
    PURR_CHECK(purr_session_open(m->host, purr_loopback_endpoint(m->net, 1)));
    purr_session_join(m->joiner, purr_loopback_endpoint(m->net, 2), purr_loopback_address(1), 0);
}

static void jm_run(jm_match *m, const double seconds)
{
    for (const double until = m->now + seconds; m->now < until;) {
        m->now += 1.0 / 60.0;
        purr_loopback_set_time(m->net, m->now);
        purr_session_update(m->host, m->now);
        purr_session_update(m->joiner, m->now);
        for (purr_session_event e; purr_session_next_event(m->joiner, &e);) {
            if (e.kind != PURR_SESSION_DISCONNECTED_EVENT) continue;
            m->disconnected++;
            m->reason = e.reason;
            memcpy(m->message, e.message, sizeof m->message);
        }
        const jm_world *host = purr_session_server_world(m->host);
        if (!host) continue;
        m->hashes[host->ticks % 256u] = jm_hash(host);
        m->hashed[host->ticks % 256u] = host->ticks;
        const jm_world *had = purr_session_view(m->joiner).verified;
        if (!had || m->hashed[had->ticks % 256u] != had->ticks) continue;
        m->checked++;
        m->differed += jm_hash(had) != m->hashes[had->ticks % 256u];
    }
}

static void jm_close(jm_match *m)
{
    purr_session_destroy(m->joiner);
    purr_session_destroy(m->host);
    purr_loopback_destroy(m->net);
    purr_memory_set_world_most(0);
    jm_takes = 0;
}

// Chunks late, out of order, lost, and made again from spares: a world past what has its memory at once comes whole
PURR_TEST(join_memory_a_big_world_comes_whole_in_parts)
{
    const purr_net_conditions conditions[] = {{0}, {.latency = 0.03, .jitter = 0.03, .loss = 0.08}};
    for (uint32_t i = 0; i < 2u; i++) {
        jm_match *m = malloc(sizeof *m);
        PURR_REQUIRE(m);
        jm_open(m, conditions[i]);
        jm_run(m, 4.0);
        PURR_CHECK(purr_session_status_of(m->joiner).client.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(m->checked > 60u && m->differed == 0 && m->disconnected == 0);
        jm_close(m);
        free(m);
    }
}

// More than a match may have here: said by its size already, or only as it's loaded. The joiner hears why, once, and
// the host's match goes on without it
PURR_TEST(join_memory_a_world_too_big_ends_the_join_and_says_why)
{
    const uint64_t most[] = {2u << 20, 64u << 20}, takes[] = {0, 512u << 20};
    const char *said[] = {"(2.0 MB)", "(64.0 MB)"};
    for (uint32_t i = 0; i < 2u; i++) {
        jm_match *m = malloc(sizeof *m);
        PURR_REQUIRE(m);
        jm_open(m, (purr_net_conditions){0});
        purr_memory_set_world_most(most[i]);
        jm_takes = takes[i];
        jm_run(m, 3.0);
        PURR_CHECK(purr_session_status_of(m->joiner).client.state == PURR_SESSION_OFFLINE);
        PURR_CHECK(m->disconnected == 1 && m->reason == PURR_DISCONNECT_FAILED);
        PURR_CHECK(strstr(m->message, "more memory than a match may have") != NULL && strstr(m->message, said[i]) != NULL);
        const jm_world *host = purr_session_server_world(m->host);
        PURR_CHECK(host && host->ticks > 100u);
        // With room again, the same machine joins
        purr_memory_set_world_most((uint64_t)1 << 30);
        purr_session_join(m->joiner, purr_loopback_endpoint(m->net, 3), purr_loopback_address(1), m->now);
        jm_run(m, 2.0);
        PURR_CHECK(purr_session_status_of(m->joiner).client.state == PURR_SESSION_CONNECTED && m->differed == 0);
        jm_close(m);
        free(m);
    }
}

// ---------------------------------------------------------------------------
// A server that says a size and sends little of it

static uint64_t jm_tag(const uint64_t cookie, const uint32_t nonce)
{
    return cookie ^ purr_hash_end(PURR_HASH_START ^ ((uint64_t)nonce * 0x9E3779B97F4A7C15ull));
}

// The program's memory in MB, as it says it to a person; 0 where the system doesn't
static double jm_used(void)
{
    char text[512];
    purr_memory_figures(text, sizeof text);
    double amount = 0;
    char unit[3] = "";
    if (sscanf(text, "this program has %lf %2s", &amount, unit) != 2) return 0;
    return unit[0] == 'G' ? amount * 1024.0 : amount;
}

// AddressSanitizer keeps up to 256 MB of what was freed, which the system counts as the program's: what's still
// allocated is asked of it, and the system's figure is held to that much more
#if defined(JM_ASAN)
#define JM_FREED 256.0
static double jm_allocated(void) { return (double)__sanitizer_get_current_allocated_bytes() / (1024.0 * 1024.0); }
#else
#define JM_FREED 0.0
static double jm_allocated(void) { return 0; }
#endif

#define JM_COOKIE 0xC00C1Eull
#define JM_PART (PURR_NET_MTU - 200u)

static uint32_t jm_welcome(uint8_t *out, const uint32_t nonce, const uint32_t number, const uint32_t size)
{
    purr_writer w = {out, 128u, 0, false, false};
    purr_write_u16(&w, 0x5449u);
    purr_write_u8(&w, 44u); // PROTOCOL
    purr_write_u8(&w, 2u);  // WELCOME
    purr_write_u32(&w, nonce);
    purr_write_varint(&w, 1);
    purr_write_u8(&w, 0);
    purr_write_u32(&w, 60);
    purr_write_u32(&w, 5);
    purr_write_u32(&w, 5); // The tick, number, kind (a whole world), size and chunks of what it's being sent
    purr_write_u32(&w, number);
    purr_write_u8(&w, 0);
    purr_write_u32(&w, size);
    purr_write_u32(&w, size / JM_PART + (size % JM_PART != 0u));
    purr_write_u16(&w, 0);
    purr_write_u16(&w, 0);
    purr_write_u16(&w, 0);
    purr_write_u64(&w, JM_COOKIE);
    purr_write_u16(&w, PURR_NET_MTU);
    return w.overflow ? 0u : w.size;
}

static uint32_t jm_chunk(uint8_t *out, const uint32_t nonce, const uint32_t number, const uint32_t index)
{
    static const uint8_t zeros[JM_PART];
    purr_writer w = {out, PURR_NET_MTU, 0, false, false};
    purr_write_u16(&w, 0x5449u);
    purr_write_u8(&w, 0x80u | 4u); // CHUNK
    purr_write_u64(&w, jm_tag(JM_COOKIE, nonce));
    purr_write_u8(&w, 0u);
    purr_write_u32(&w, number);
    purr_write_u32(&w, index);
    purr_write_u16(&w, (uint16_t)JM_PART);
    purr_write_bytes(&w, zeros, JM_PART);
    return w.overflow ? 0u : w.size;
}

PURR_TEST(join_memory_a_size_said_costs_none_until_it_comes)
{
    const uint32_t claimed = 4000u * JM_PART * 1000u; // 4 GB
    for (uint32_t refused = 0; refused < 2u; refused++) {
        purr_memory_set_world_most((uint64_t)(refused ? 1u : 8u) << 30);
        purr_loopback *net = purr_loopback_create(8086);
        const purr_transport server = purr_loopback_endpoint(net, 1);
        purr_client *client = purr_client_create(&(purr_client_desc){.game = &jm_game,
            .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1), .lead = 2}, 0);
        PURR_REQUIRE(client);
        double now = 0.01;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        uint8_t data[PURR_NET_MTU];
        purr_address from;
        const uint32_t size = server.receive(server.self, &from, data, sizeof data);
        PURR_REQUIRE(size > 48u && data[3] == 1u); // HELLO
        purr_reader r = {data, size, 44u, false};
        const uint32_t nonce = purr_read_u32(&r);
        const double before = jm_used(), allocated = jm_allocated();
        // The same said again and again, and of each a few chunks from anywhere in it
        for (uint32_t number = 1; number <= 20u; number++) {
            server.send(server.self, from, data, jm_welcome(data, nonce, number, claimed));
            for (uint32_t k = 0; k < 8u; k++) {
                server.send(server.self, from, data, jm_chunk(data, nonce, number, 4000u * 1000u - 1u - k * 499999u));
            }
            now += 0.01;
            purr_loopback_set_time(net, now);
            purr_client_update(client, now);
        }
        const purr_client_status status = purr_client_status_of(client);
        PURR_CHECK(status.player.id == 2u);
        PURR_CHECK(status.state == (refused ? PURR_SESSION_OFFLINE : PURR_SESSION_CONNECTING));
        PURR_CHECK(!refused || (status.reason == PURR_DISCONNECT_FAILED && strstr(status.message, "(1.0 GB)")));
        PURR_CHECK(jm_allocated() < allocated + 64.0);
        PURR_CHECK(jm_used() < before + JM_FREED + 64.0);
        purr_client_destroy(client);
        purr_loopback_destroy(net);
    }
    purr_memory_set_world_most(0);
}

// ---------------------------------------------------------------------------
// What reads a world

// Whether `size` bytes at `data` are read within `most`, and whether it was the budget that said no
typedef bool (*jm_reads)(purr_delta_reader *d);
static bool jm_within(const jm_reads reads, const uint8_t *data, const uint32_t size, const uint64_t most, bool *refused)
{
    purr_delta_reader d;
    uint64_t hash = 0;
    purr_budget budget = {.left = most};
    purr_budget_use(&budget);
    const bool ok = purr_delta_open(&d, data, size, false, &hash) && reads(&d);
    purr_budget_use(NULL);
    *refused = budget.refused;
    return ok;
}

// The least budget it's read within, to a hundredth
static uint64_t jm_least(const jm_reads reads, const uint8_t *data, const uint32_t size)
{
    uint64_t low = 0, high = (uint64_t)1 << 32;
    bool refused;
    while (high - low > high / 100u) {
        const uint64_t most = low + (high - low) / 2u;
        if (jm_within(reads, data, size, most, &refused)) high = most;
        else low = most;
    }
    return high;
}

static const uint32_t jm_sizes[] = {sizeof(purr_entity), 256u};
static const purr_columns jm_columns = {2, 8, jm_sizes};

static bool jm_reads_table(purr_delta_reader *d)
{
    purr_table t = {0};
    const bool ok = purr_table_unpack_delta(&t, NULL, &jm_columns, d);
    purr_table_free(&t, &jm_columns);
    return ok;
}

static bool jm_reads_entities(purr_delta_reader *d)
{
    purr_entities t = {0};
    const bool ok = purr_entities_unpack_delta(&t, NULL, d);
    purr_entities_free(&t);
    return ok;
}

static bool jm_reads_heaps(purr_delta_reader *d)
{
    purr_heaps hs = {0};
    const bool ok = purr_heaps_unpack_delta(&hs, NULL, d);
    purr_heaps_free(&hs);
    return ok;
}

PURR_TEST(join_memory_what_reads_a_world_keeps_to_its_budget)
{
    // Each of megabytes that pack to very little
    purr_table t = {0};
    for (uint32_t i = 0; i < 40000u; i++) purr_table_add(&t, &jm_columns);
    purr_entities entities = {0};
    for (uint32_t i = 0; i < 100000u; i++) purr_entity_create(&entities);
    purr_heaps hs = {0};
    for (uint32_t i = 0; i < 64u; i++) purr_heap_alloc(purr_heaps_of(&hs, 0), 200000u);
    const jm_reads reads[] = {jm_reads_table, jm_reads_entities, jm_reads_heaps};
    const uint64_t holds[] = {40000u * (256u + 16u), 100000u * sizeof(purr_entity_slot), 64u * 200000u};
    for (uint32_t i = 0; i < 3u; i++) {
        purr_delta_writer d;
        purr_delta_begin(&d, false, NULL, 0, 42);
        if (i == 0) purr_table_pack_delta(&t, NULL, &jm_columns, &d);
        if (i == 1) purr_entities_pack_delta(&entities, NULL, &d);
        if (i == 2) purr_heaps_pack_delta(&hs, NULL, &d);
        uint32_t size = 0;
        uint8_t *data = purr_delta_end(&d, &size);
        PURR_REQUIRE(data);
        bool refused = false;
        PURR_CHECK(!jm_within(reads[i], data, size, holds[i] / 2u, &refused) && refused);
        PURR_CHECK(jm_within(reads[i], data, size, holds[i] * 4u, &refused) && !refused);
        // Counted as about what it is: all of it, and not much that isn't
        const uint64_t least = jm_least(reads[i], data, size);
        PURR_CHECK(least >= holds[i] && least < holds[i] * 5u / 2u);
        // Bytes that end early aren't a world, and it isn't the budget that says so
        PURR_CHECK(!jm_within(reads[i], data, size / 2u, holds[i] * 4u, &refused) && !refused);
        // With no budget begun nothing is refused
        purr_delta_reader back;
        uint64_t hash = 0;
        PURR_CHECK(purr_delta_open(&back, data, size, false, &hash) && reads[i](&back));
        free(data);
    }
    purr_table_free(&t, &jm_columns);
    purr_entities_free(&entities);
    purr_heaps_free(&hs);
}

PURR_TEST(join_memory_a_machine_says_what_a_world_may_take)
{
    purr_memory_set_world_most(0);
    const uint64_t most = purr_memory_world_most();
    PURR_CHECK(most >= (uint64_t)256 << 20 && most == purr_memory_world_most());
    purr_budget budget = {.left = 100}, other = {.left = 100};
    PURR_CHECK(!purr_budget_use(&budget));
    PURR_CHECK(purr_budget_take(60) && purr_budget_take(40) && !purr_budget_take(1) && !purr_budget_take(0));
    PURR_CHECK(budget.refused && purr_budget_use(&other) == &budget);
    PURR_CHECK(purr_budget_take(100) && !other.refused);
    PURR_CHECK(purr_budget_use(NULL) == &other && purr_budget_take(UINT64_MAX) && !other.refused);
}
