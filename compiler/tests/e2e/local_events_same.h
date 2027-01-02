#pragma once

// The match of local_events_same.purr and local_events_plain.purr (the same game without its local events and
// handlers). Such events cost the match nothing, so both worlds, and what their machines send each other, are
// the same: the entities spawned after such an event is sent among them (Dust), whose identities are in every
// number below. Each game's test plays these scripts and checks the numbers.
//
// A world's bytes start with its struct, which holds pointers, so they differ where pointers are 4 bytes (the
// web). When worlds' storage or transfer changes on purpose, the tests print what they got; both games must
// print the same.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

#define SAME_HASH UINT64_C(0x5D7D7271B94D3576)
#define SAME_SERVER_SENT 23422u
#define SAME_CLIENTS_SENT 7239u
#define SAME_WHOLE_SIZE 386u
#define SAME_WHOLE UINT64_C(0x23B03B8274AB2246)
#define SAME_DELTA_SIZE 157u
#define SAME_DELTA UINT64_C(0xDBAC79CEC4BFCB04)
// The raw header's pins are the platform's, and grew on 2026-12-05 with the entity table's header (its count
// of slot writes and its retired spans, purr/entity.h: zeros in a raw save, like the rest of that header), and
// again that night with the table's list of the entities that went (24 bytes, 16 where pointers are 4): the
// packed bytes are the ones before with that many zeros put in where the table's header ended, every other
// byte the same, and the hash, the whole world and the delta are what they were. On 2026-12-15 the same again, by
// as many bytes, for when each archetype last changed (arch_moves and the two after it). On 2026-12-24 every number
// but the sizes of the struct, the raw save and the delta, for the bit of each player who was in the match before
// (PURR_PLAYER_BEFORE): with it cleared they are what they were
// On 2026-12-25 by 24 zeros more, for what the table works out of its own rows (external_birth, order_watch_bits,
// order_watch_all, correction_marks), on 2026-12-31 by 8 more (unplaced), and on 2027-01-01 by 8 (orders_as)
// On 2026-12-30 what the server sent by 6 bytes, for the inputs it tells before their ticks (earlyInputs)
#if UINTPTR_MAX > 0xFFFFFFFFu
#define SAME_WORLD_SIZE 704u
#define SAME_PACKED_SIZE 1203u
#define SAME_PACKED UINT64_C(0xD4BF5F57A4A1D24D)
#else
#define SAME_WORLD_SIZE 624u
#define SAME_PACKED_SIZE 1123u
#define SAME_PACKED UINT64_C(0xCF8DC45FBA710FED)
#endif

static uint64_t same_bytes_hash(const uint8_t *bytes, const uint32_t size)
{
    uint64_t h = UINT64_C(0xCBF29CE484222325); // FNV-1a
    for (uint32_t i = 0; i < size; i++) h = (h ^ bytes[i]) * UINT64_C(0x100000001B3);
    return h;
}

static float same_push(const uint32_t tick)
{
    return tick % 40u < 6u ? 1.0f : tick % 70u == 3u ? -2.0f : 0.0f;
}

// Plays 240 ticks on `w`, each run by `tick`, and checks the world it ends
// with.
static void same_match_check(purr_world *w, purr_world *base, void (*tick)(purr_world *w))
{
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_player_joined(w, purr_player_from_index(0));
    purr_world_player_joined(w, purr_player_from_index(1));
    for (uint32_t t = 0; t < 240u; t++) {
        purr_world_set_input(w, purr_player_from_index(1), (Controls){.push = same_push(t)});
        if (t == 100u) purr_world_copy(base, w);
        tick(w);
    }
    const uint64_t hash = purr_world_hash(w);
    const uint32_t packed_size = purr_world_pack(w, NULL, 0);
    uint8_t *packed = malloc(packed_size);
    purr_world_pack(w, packed, packed_size);
    uint32_t whole_size;
    uint8_t *whole = purr_world_pack_delta(w, NULL, NULL, 0, &whole_size);
    uint32_t delta_size;
    uint8_t *delta = purr_world_pack_delta(w, base, NULL, 0, &delta_size);
    const uint64_t packed_hash = same_bytes_hash(packed, packed_size);
    const uint64_t whole_hash = same_bytes_hash(whole, whole_size);
    const uint64_t delta_hash = same_bytes_hash(delta, delta_size);
    const bool same = sizeof *w == SAME_WORLD_SIZE && hash == SAME_HASH && packed_size == SAME_PACKED_SIZE
                   && packed_hash == SAME_PACKED && whole_size == SAME_WHOLE_SIZE && whole_hash == SAME_WHOLE
                   && delta_size == SAME_DELTA_SIZE && delta_hash == SAME_DELTA;
    if (!same) {
        printf("    world %uu\n    hash 0x%016llX\n    packed %uu 0x%016llX\n    whole %uu 0x%016llX\n    delta %uu 0x%016llX\n",
               (unsigned)sizeof *w, (unsigned long long)hash, (unsigned)packed_size, (unsigned long long)packed_hash,
               (unsigned)whole_size, (unsigned long long)whole_hash, (unsigned)delta_size, (unsigned long long)delta_hash);
    }
    PURR_CHECK(same);
    PURR_CHECK(w->Field.bounces > 4);
    free(packed);
    free(whole);
    free(delta);
}

typedef struct same_counted {
    purr_transport inner;
    uint64_t sent;
} same_counted;

static void same_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    same_counted *c = self;
    c->sent += size;
    c->inner.send(c->inner.self, to, data, size);
}

static uint32_t same_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    same_counted *c = self;
    return c->inner.receive(c->inner.self, from, data, capacity);
}

static void same_close(void *self)
{
    same_counted *c = self;
    if (c->inner.close) c->inner.close(c->inner.self);
}

static purr_transport same_count(same_counted *c, const purr_transport inner)
{
    *c = (same_counted){.inner = inner};
    return (purr_transport){.self = c, .send = same_send, .receive = same_receive, .close = same_close};
}

static int same_who[2] = {0, 1};

static void same_sample(void *user, const uint32_t tick, void *input)
{
    *(Controls *)input = (Controls){.push = *(const int *)user == 1 ? same_push(tick) : 0.0f};
}

// A server and two players on a loopback network with latency, for three seconds of made-up time. If given a log,
// the first player's machine hears the match's events into `events`, and `frame` runs after each of its updates.
static void same_traffic_check(purr_event_log *events, void (*frame)(const purr_client *first))
{
    static same_counted counted[3];
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(77);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60,
                                   .transports = {same_count(&counted[0], purr_loopback_endpoint(net, 1))}};
    purr_server *server = purr_server_create(&desc, now);
    purr_client *clients[2];
    for (int i = 0; i < 2; i++) {
        const purr_client_desc client = {
            .game = &purr_game_api,
            .transport = same_count(&counted[i + 1], purr_loopback_endpoint(net, (uint32_t)i + 2u)),
            .server = purr_loopback_address(1),
            .sample = same_sample,
            .user = &same_who[i],
            .lead = 2,
            .events = i == 0 ? events : NULL,
        };
        clients[i] = purr_client_create(&client, now);
    }
    bool odd = false;
    while (now < 3.0) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) purr_client_update(clients[i], now);
        purr_server_update(server, now);
        if (frame) frame(clients[0]);
    }
    const uint64_t server_sent = counted[0].sent;
    const uint64_t clients_sent = counted[1].sent + counted[2].sent;
    const purr_world *match = purr_server_world(server);
    PURR_CHECK(match->Time.tick > 150 && match->Field.bounces > 6);
    PURR_CHECK(purr_client_status_of(clients[0]).again_ticks > 0);
    for (int i = 0; i < 2; i++) PURR_CHECK(purr_client_status_of(clients[i]).resyncs == 0 && purr_client_status_of(clients[i]).world_resends == 0);
    const bool same = server_sent == SAME_SERVER_SENT && clients_sent == SAME_CLIENTS_SENT;
    if (!same) printf("    server sent %lluu\n    clients sent %lluu\n", (unsigned long long)server_sent, (unsigned long long)clients_sent);
    PURR_CHECK(same);
    for (int i = 0; i < 2; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
