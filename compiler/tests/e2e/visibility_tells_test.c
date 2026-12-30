#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// How long what a player is sent is must not tell that something is hidden from them, or how much: two matches that
// differ only in how many entities nobody may see (visibility_tells.purr) send every player datagrams of the same
// lengths at the same times, over a loopback network in made-up time. That holds for a player whose machine lies about
// how many entities it has too (purr_game.client_rows): all it gets for that is longer names

#define PLAYERS 2
#define TICKS 900
#define SENT_MOST 8192u

typedef struct sent {
    double at;
    uint32_t size;
    uint16_t to;
} sent;

typedef struct wire {
    purr_transport inner;
    const double *now;
    sent *sent;
    uint32_t count;
} wire;

static void wire_send(void *self, purr_address to, const void *data, uint32_t size)
{
    wire *w = self;
    if (w->count < SENT_MOST) w->sent[w->count] = (sent){*w->now, size, to.port};
    w->count++;
    w->inner.send(w->inner.self, to, data, size);
}
static uint32_t wire_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    wire *w = self;
    return w->inner.receive(w->inner.self, from, data, capacity);
}
static void wire_close(void *self) { wire *w = self; if (w->inner.close) w->inner.close(w->inner.self); }

// How many entities the den makes before each of these ticks, in the match that hides many
static const struct { uint32_t tick; int makes; } MORE[] = {{30, 3000}, {400, 9000}};
static bool many;

static void ticked(void *world, const purr_jobs *jobs, purr_event_log *logs, purr_event_log *all)
{
    purr_world *w = world;
    for (size_t k = 0; many && k < sizeof MORE / sizeof *MORE; k++) {
        if ((uint32_t)w->Time.tick != MORE[k].tick) continue;
        for (uint32_t i = 0; i < w->entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, i);
            if (purr_entity_alive(&w->entities, e) && purr_has_Den(w, e)) {
                Den den = purr_get_Den(w, e);
                den.makes = MORE[k].makes;
                PURR_CHECK(purr_set_Den(w, e, den));
            }
        }
    }
    purr_game_api.tick_client_events(world, jobs, logs, all);
}

typedef struct played {
    sent *sent;
    uint32_t count, repairs, entities;
    uint64_t bytes;
} played;

static uint64_t says_none(const void *world) { (void)world; return 0; }
static uint64_t says_all(const void *world) { (void)world; return UINT64_MAX; }

static void play(const bool hides_many, uint64_t (*says)(const void *world), played *p)
{
    many = hides_many;
    purr_game players_game = purr_game_api;
    if (says) players_game.client_rows = says;
    purr_game game = purr_game_api;
    game.tick_client_events = ticked;
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(20261230);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    wire out = {.inner = purr_loopback_endpoint(net, 1), .now = &now, .sent = calloc(SENT_MOST, sizeof(sent))};
    PURR_REQUIRE(out.sent);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60,
        .transports = {{.self = &out, .send = wire_send, .receive = wire_receive, .close = wire_close}}}, now);
    PURR_REQUIRE(server);
    purr_client *clients[PLAYERS];
    for (uint32_t i = 0; i < PLAYERS; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){.game = &players_game, .transport = purr_loopback_endpoint(net, i + 2u),
            .server = purr_loopback_address(1), .lead = 2}, now);
        PURR_REQUIRE(clients[i]);
    }
    for (int tick = 0; tick < TICKS; tick++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (uint32_t i = 0; i < PLAYERS; i++) purr_client_update(clients[i], now);
        purr_server_update(server, now);
    }
    *p = (played){.sent = out.sent, .count = out.count};
    for (uint32_t i = 0; i < out.count && i < SENT_MOST; i++) p->bytes += out.sent[i].size;
    const purr_world *match = purr_server_world(server);
    for (uint32_t i = 0; i < match->entities.next_unused; i++) {
        p->entities += purr_entity_alive(&match->entities, purr_entity_in_slot(&match->entities, i));
    }
    for (uint32_t i = 0; i < PLAYERS; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0);
        p->repairs += status.repairs;
        purr_client_destroy(clients[i]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// Plays the match with few hidden and with many, and holds what was sent to be the same; how many bytes that was
static uint64_t both(uint64_t (*says)(const void *world), const char *who)
{
    played few = {0}, lots = {0};
    play(false, says, &few);
    play(true, says, &lots);
    printf("    %s: %u and %u entities, %u and %u datagrams, %u and %u repairs, %u and %u bytes\n", who, few.entities, lots.entities,
           few.count, lots.count, few.repairs, lots.repairs, (uint32_t)few.bytes, (uint32_t)lots.bytes);
    PURR_CHECK(lots.entities > few.entities + 10000u);
    PURR_CHECK(few.repairs > 20u && few.repairs == lots.repairs);
    PURR_CHECK(few.count == lots.count && few.count < SENT_MOST);
    for (uint32_t i = 0; few.sent && lots.sent && i < few.count && i < lots.count && i < SENT_MOST; i++) {
        const sent *a = &few.sent[i], *b = &lots.sent[i];
        if (a->at == b->at && a->size == b->size && a->to == b->to) continue;
        printf("    datagram %u: %u bytes to %u at %.3f, and %u to %u at %.3f\n", i, a->size, a->to, a->at, b->size, b->to, b->at);
        PURR_CHECK(false);
        break;
    }
    free(few.sent);
    free(lots.sent);
    return few.bytes;
}

PURR_TEST(what_a_player_is_sent_tells_nothing_of_how_much_is_hidden)
{
    const uint64_t honest = both(NULL, "honest");
    const uint64_t none = both(says_none, "says it has none"), all = both(says_all, "says it has all there can be");
    // A name is 3 to 8 bytes, whatever is said
    PURR_CHECK(none <= honest && all > honest && all < honest * 2u);
}
