#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "early_game.h"
#include "purr/session.h"
#include "purr_test.h"

// The others' inputs before a server runs their ticks (engine/src/session_early_host.h), over a network that is as far, as
// uneven and as lossy as it's told to be. Whatever comes early, late, twice or never, every machine's confirmed ticks are
// the server's, and no world is sent again: also where a tick only came without what was told before (early_shorten).

enum { HOSTED_TICKS = 800, HOSTED_MOST = HOSTED_TICKS + 256, HOSTED_BOX = 512, HOSTED_SEEN = 4096 };

typedef struct hosted_datagram {
    double at;
    uint32_t from, size;
    uint8_t *data;
} hosted_datagram;

typedef struct hosted_way {
    bool early;
    double trip, uneven;  // Seconds one way, and the most on top of it
    uint32_t lost, twice; // Out of 100 datagrams
    uint32_t misses;      // One in this many datagrams of the server's to each player is lost, never two in a row: 0 for none
    bool sure;            // Every connection brings everything, in order (purr_transport.reliable)...
    bool stalls;          // ...but stands still for a while at times
    bool busy;            // Every player has another input every tick
    double frame;         // Seconds between the server's updates: 0 for four a tick
    bool deltas, bits, spends, sanitizes, predicts;
    bool unread;          // The last byte is another every tick, and no tick reads it
    bool plays;           // The server's machine has a player of its own
    bool alters;          // The server's ticks have another input than some a player sent (a view time it can't take)
    bool leaves;          // The last player goes and comes back
    uint32_t reloads;     // New code as the match runs, on every machine: HOSTED_...
} hosted_way;

enum {
    HOSTED_SAME = 1,      // Each machine at a moment of its own
    HOSTED_TURNS = 2,     // ...and it hears early, or no longer does
    HOSTED_LAYOUT = 3,    // Another layout, on all of them at once
    HOSTED_BUILDS = 3,    // How many a match runs, one after the other
};

typedef struct hosted_seen {
    uint32_t tick;
    uint8_t inputs[HEARD_PLAYERS][HEARD_INPUT];
} hosted_seen;

typedef struct hosted_machine {
    purr_session *s;
    uint32_t number, dice; // 0 the server's
    double next, arrived;
    hosted_datagram box[HOSTED_BOX];
    uint32_t boxed;
    bool open;
    uint8_t now[HEARD_INPUT];
    hosted_seen seen[HOSTED_SEEN]; // The newest tick each of its frames showed
    uint32_t frames;
    uint32_t build;
    uint64_t bytes, packets; // To it
    double newest; // When the last datagram to it comes, where they come in order
} hosted_machine;

static struct {
    hosted_way way;
    purr_game game, server;
    purr_game builds[HOSTED_BUILDS][2]; // Of the players and of the server
    double now;
    uint32_t dice;
    hosted_machine machines[HEARD_PLAYERS + 1];
    uint8_t truth[HOSTED_MOST][HEARD_PLAYERS][HEARD_INPUT]; // What each player's machine sampled
    uint64_t hashes[HOSTED_MOST];
} hosted;

static uint32_t hosted_throw(uint32_t *dice, const uint32_t sides)
{
    *dice = *dice * 1664525u + 1013904223u;
    return (*dice >> 8) % sides;
}

static void hosted_send(void *self, purr_address to, const void *data, uint32_t size)
{
    const hosted_machine *me = self;
    uint32_t target = 0;
    while (target <= HEARD_PLAYERS && !purr_address_equal(to, purr_loopback_address(target + 1))) target++;
    PURR_REQUIRE(target <= HEARD_PLAYERS);
    hosted_machine *other = &hosted.machines[target];
    other->bytes += size, other->packets++;
    if (!other->open || hosted_throw(&hosted.dice, 100) < hosted.way.lost) return;
    if (hosted.way.misses && target && other->packets % hosted.way.misses == 0) return;
    for (uint32_t copies = hosted_throw(&hosted.dice, 100) < hosted.way.twice ? 2 : 1; copies; copies--) {
        PURR_REQUIRE(other->boxed < HOSTED_BOX);
        hosted_datagram *d = &other->box[other->boxed++];
        *d = (hosted_datagram){.at = hosted.now + hosted.way.trip + hosted.way.uneven * hosted_throw(&hosted.dice, 1000) / 1000.0,
                               .from = me->number, .size = size, .data = malloc(size)};
        if (hosted.way.sure && d->at <= other->newest) d->at = other->newest + 1e-7;
        other->newest = d->at;
        PURR_REQUIRE(d->data);
        memcpy(d->data, data, size);
    }
}

static uint32_t hosted_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    hosted_machine *me = self;
    if (hosted.way.stalls && hosted.now > 2.0 && fmod(hosted.now + me->number * 0.31, 1.7) < 0.35) return 0;
    uint32_t first = UINT32_MAX;
    for (uint32_t i = 0; i < me->boxed; i++) {
        if (me->box[i].at <= hosted.now && (first == UINT32_MAX || me->box[i].at < me->box[first].at)) first = i;
    }
    if (first == UINT32_MAX) return 0;
    const hosted_datagram d = me->box[first];
    me->box[first] = me->box[--me->boxed];
    me->arrived = d.at;
    *from = purr_loopback_address(d.from + 1);
    const uint32_t size = d.size <= capacity ? d.size : 0;
    memcpy(data, d.data, size);
    free(d.data);
    return size;
}

static void hosted_close(void *self)
{
    hosted_machine *me = self;
    me->open = false;
    while (me->boxed) free(me->box[--me->boxed].data);
}

static double hosted_clock(void *self) { (void)self; return hosted.now; }
static double hosted_arrived(void *self) { return ((hosted_machine *)self)->arrived; }
static bool hosted_reliable(void *self, purr_address to) { (void)self, (void)to; return true; }

static purr_transport hosted_network(hosted_machine *m)
{
    m->open = true;
    return (purr_transport){.self = m, .send = hosted_send, .receive = hosted_receive, .close = hosted_close,
                            .clock = hosted_clock, .arrived = hosted_arrived,
                            .reliable = hosted.way.sure ? hosted_reliable : NULL};
}

static void hosted_sample(void *user, uint32_t tick, void *input)
{
    hosted_machine *m = user;
    if (!hosted_throw(&m->dice, 9)) m->now[hosted_throw(&m->dice, 2)] = (uint8_t)hosted_throw(&m->dice, 3);
    if (hosted.way.busy) m->now[1] = (uint8_t)(m->now[1] + 1u + hosted_throw(&m->dice, 200));
    m->now[2] = hosted.way.spends ? (uint8_t)(tick / 16u % 2u * hosted_throw(&m->dice, 3)) : hosted.way.unread ? (uint8_t)tick : 0;
    memcpy(input, m->now, HEARD_INPUT);
    const purr_player_id me = purr_session_status_of(m->s).client.player;
    const int32_t p = purr_player_index(me);
    if (tick < HOSTED_MOST && p >= 0 && p < HEARD_PLAYERS) memcpy(hosted.truth[tick][p], input, HEARD_INPUT);
}

static purr_view_time hosted_viewed(const void *input) { (void)input; return (purr_view_time){0}; }

static void hosted_view(void *input, purr_view_time view)
{
    (void)view;
    if (((uint8_t *)input)[0] == 2) ((uint8_t *)input)[1] ^= 1;
}

static bool hosted_carry(void *user, const void *from, void *to)
{
    (void)user;
    heard_copy(to, from);
    return true;
}

// Has a machine take the build that's due for it as the server's world is at `tick`
static void hosted_reload(hosted_machine *m, const uint32_t tick)
{
    const uint32_t wait = hosted.way.reloads == HOSTED_LAYOUT ? 0 : m->number * 7u % 19u;
    if (!hosted.way.reloads || m->build + 1u == HOSTED_BUILDS || tick < 250u * (m->build + 1u) + wait) return;
    const purr_game *next = &hosted.builds[++m->build][!m->number];
    if (hosted.way.reloads == HOSTED_LAYOUT) PURR_CHECK(purr_session_migrate(m->s, next, hosted_carry, NULL));
    else purr_session_set_game(m->s, next);
}

typedef struct hosted_played {
    double known; // How much of what the others did was right in the newest predicted tick
    double again, bytes, packets; // Ticks run again, and what a player is sent, a tick
    double behind; // Ticks from the server's to the last one confirmed
    uint32_t wrong;
} hosted_played;

static hosted_played hosted_match(const uint32_t dice, const hosted_way way)
{
    memset(&hosted, 0, sizeof hosted);
    hosted.way = way;
    hosted.dice = dice;
    hosted.game = heard_game;
    purr_game *g = &hosted.game;
    g->early_inputs = way.early;
    g->set_server_input = heard_set_server;
    if (way.deltas) {
        g->write_input_delta = heard_write_changes;
        g->read_input_delta = heard_read_changes;
        g->max_input_bytes = HEARD_INPUT + 1;
    }
    if (way.bits) {
        g->write_input_delta_bits = heard_write_bits, g->read_input_delta_bits = heard_read_bits;
        g->max_input_bytes = HEARD_INPUT + 1;
    }
    if (way.predicts) g->predict_inputs = heard_predict;
    if (way.spends) g->spend_input = heard_spend, g->owe_input = heard_owe, g->tick = heard_tick_moving;
    if (way.sanitizes) g->set_input = heard_set_moving, g->sanitize_input = heard_sanitize_moving;
    if (way.unread) g->tick = heard_tick_unread, g->hash_world = heard_hash_unread, g->give_unread = heard_give_unread;
    hosted.server = hosted.game;
    if (way.alters) hosted.server.view_time = hosted_viewed, hosted.server.set_view_time = hosted_view;
    for (uint32_t k = 0; k < HOSTED_BUILDS; k++) {
        for (uint32_t own = 0; own < 2; own++) {
            purr_game *build = &hosted.builds[k][own];
            *build = own ? hosted.server : hosted.game;
            if (way.reloads == HOSTED_TURNS && k % 2) build->early_inputs = !way.early;
            if (way.reloads == HOSTED_LAYOUT) build->hash += k, build->max_input_bytes += k * 5u;
        }
    }
    const double frame = 1.0 / 60.0, server_frame = way.frame > 0.0 ? way.frame : frame / 4.0;
    for (uint32_t i = 0; i <= HEARD_PLAYERS; i++) {
        hosted_machine *m = &hosted.machines[i];
        m->number = i;
        m->dice = dice * 31u + i;
        m->next = i ? frame * hosted_throw(&hosted.dice, 1000) / 1000.0 : 0.0;
        m->s = purr_session_create(&(purr_session_desc){.game = &hosted.builds[0][!i], .seed = 87, .sample = hosted_sample, .user = m});
        PURR_CHECK(m->s);
        if (!i) {
            purr_session_play(m->s, way.plays);
            purr_session_start(m->s, NULL, 0);
            PURR_CHECK(purr_session_open(m->s, hosted_network(m)));
        } else if (i < HEARD_PLAYERS || !way.plays) {
            purr_session_join(m->s, hosted_network(m), purr_loopback_address(1), 0);
        }
    }
    const uint32_t clients = way.plays ? HEARD_PLAYERS - 1u : HEARD_PLAYERS;
    hosted_played played = {0};
    uint32_t confirmed = 0;
    const heard_world *server = NULL;
    for (uint64_t k = 0; !server || server->tick < HOSTED_TICKS; k++) {
        hosted.now = (double)k / 960.0;
        const uint32_t at = server ? server->tick : 0;
        for (uint32_t i = 0; i <= clients; i++) hosted_reload(&hosted.machines[i], at);
        if (server) server = purr_session_world(hosted.machines[0].s);
        if (hosted.machines[0].next <= hosted.now) {
            hosted.machines[0].next += server_frame;
            const uint32_t before = server ? server->tick : 0;
            purr_session_update(hosted.machines[0].s, hosted.now);
            server = purr_session_world(hosted.machines[0].s);
            // (An update can run more than one: the client's own check has the ones between)
            if (server && server->tick != before && server->tick < HOSTED_MOST) hosted.hashes[server->tick] = g->hash_world(server);
        }
        for (uint32_t i = 1; i <= clients; i++) {
            hosted_machine *m = &hosted.machines[i];
            if (m->next > hosted.now) continue;
            m->next += frame;
            if (way.leaves && i == clients && server && server->tick / 200u % 2u) {
                if (purr_session_status_of(m->s).client.state != PURR_SESSION_OFFLINE) purr_session_leave(m->s);
                continue;
            }
            if (way.leaves && i == clients && server && purr_session_status_of(m->s).client.state == PURR_SESSION_OFFLINE)
                purr_session_join(m->s, hosted_network(m), purr_loopback_address(1), hosted.now);
            purr_session_update(m->s, hosted.now);
            if (purr_session_status_of(m->s).client.state != PURR_SESSION_CONNECTED) continue;
            const purr_view_worlds view = purr_session_view(m->s);
            const heard_world *verified = view.verified, *shown = purr_session_world(m->s);
            if (verified && verified->tick < HOSTED_MOST && hosted.hashes[verified->tick]) {
                confirmed++;
                played.wrong += hosted.hashes[verified->tick] != g->hash_world(verified);
                played.behind += (double)server->tick - verified->tick;
            }
            if (!shown || shown->tick < 200 || shown->tick > HOSTED_TICKS || m->frames == HOSTED_SEEN) continue;
            hosted_seen *seen = &m->seen[m->frames++];
            seen->tick = shown->tick - 1u;
            memcpy(seen->inputs, shown->inputs, sizeof seen->inputs);
        }
    }
    uint32_t known = 0, asked = 0;
    for (uint32_t i = 1; i <= clients; i++) {
        hosted_machine *m = &hosted.machines[i];
        const purr_client_status status = purr_session_status_of(m->s).client;
        const int32_t own = purr_player_index(purr_session_status_of(m->s).client.player);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        played.wrong += status.resyncs + status.world_resends;
        played.again += (double)status.again_ticks / HOSTED_TICKS / clients;
        played.bytes += (double)m->bytes / HOSTED_TICKS / clients;
        played.packets += (double)m->packets / HOSTED_TICKS / clients;
        for (uint32_t f = 0; !way.leaves && f < m->frames; f++) {
            for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
                if ((int32_t)p == own) continue;
                uint8_t truth[HEARD_INPUT];
                memcpy(truth, hosted.truth[m->seen[f].tick][p], HEARD_INPUT);
                asked++;
                known += truth[0] == m->seen[f].inputs[p][0] && truth[2] == m->seen[f].inputs[p][2];
            }
        }
    }
    PURR_CHECK(confirmed > HOSTED_TICKS);
    played.behind /= confirmed ? confirmed : 1u;
    played.known = asked ? (double)known / (double)asked : 0.0;
    for (uint32_t i = 0; i <= HEARD_PLAYERS; i++) {
        hosted_machine *m = &hosted.machines[i];
        purr_session_destroy(m->s);
    }
    return played;
}

PURR_TEST(early_host_never_changes_a_confirmed_tick)
{
    for (uint32_t i = 0; i < 96; i++) {
        const hosted_way way = {
            .early = i % 8 != 7, .trip = 0.005 + i % 5 * 0.012, .uneven = i % 3 * 0.012, .lost = i % 4 * 3, .twice = i % 6,
            .frame = i % 3 == 2 ? 1.0 / 60.0 : 0.0, .deltas = i % 2, .bits = i % 5 < 3, .spends = i / 4 % 2,
            .sanitizes = i / 4 % 2 && i / 8 % 2, .predicts = i / 16 % 2, .plays = i / 2 % 2, .leaves = i / 32 % 2,
            .alters = i % 7 < 3, .busy = i % 3 == 1, .unread = i / 4 % 2 == 0 && i % 2,
        };
        const hosted_played played = hosted_match(i * 7919u + 1u, way);
        PURR_CHECK(played.wrong == 0);
        if (!played.wrong) continue;
        printf("    match %u\n", i);
        return;
    }
}

// A developer's new code, on every machine, as the match runs: what came early before it is the last build's
PURR_TEST(early_host_goes_on_as_the_code_changes)
{
    for (uint32_t i = 0; i < 36; i++) {
        const hosted_way way = {
            .early = i % 6 < 4, .trip = 0.005 + i % 5 * 0.012, .uneven = i % 3 * 0.012, .lost = i % 4 * 2,
            .deltas = i % 2, .spends = i / 4 % 2, .plays = i / 2 % 2, .predicts = i / 8 % 2, .reloads = 1u + i % 3,
            .bits = i / 3 % 2, .busy = i / 6 % 2,
        };
        const hosted_played played = hosted_match(i * 6271u + 3u, way);
        if (played.wrong) printf("    match %u: %u wrong, early %d, reloads %u\n", i, played.wrong, way.early, way.reloads);
        PURR_CHECK(played.wrong == 0);
    }
    // Code that turns it on is heard with from there on
    hosted_way way = {.trip = 0.022, .uneven = 0.030};
    const hosted_played never = hosted_match(5, way);
    way.reloads = HOSTED_TURNS;
    PURR_CHECK(hosted_match(5, way).known > never.known);
}

// What no tick reads is another in every input, and costs no tick run again: a match of it runs as few as one that says none
PURR_TEST(early_host_runs_nothing_again_for_what_nobody_reads)
{
    for (uint32_t i = 0; i < 8; i++) {
        hosted_way way = {.trip = 0.020, .uneven = 0.004, .early = i % 2, .deltas = i / 2 % 2, .bits = i / 4, .plays = i / 2 % 2};
        const hosted_played none = hosted_match(17u + i, way);
        way.unread = true;
        const hosted_played with = hosted_match(17u + i, way);
        PURR_CHECK(!none.wrong && !with.wrong);
        PURR_CHECK(with.again < none.again * 1.1 + 0.05);
        printf("    again %.2f -> %.2f, known %.3f -> %.3f\n", none.again, with.again, none.known, with.known);
    }
}

PURR_TEST(early_host_shows_what_others_do_sooner)
{
    static const struct { const char *name; hosted_way way; } links[] = {
        {"near", {.trip = 0.010, .uneven = 0.004}},
        {"uneven", {.trip = 0.022, .uneven = 0.030, .lost = 1}},
        {"slow server frames", {.trip = 0.022, .uneven = 0.010, .frame = 1.0 / 60.0}},
        {"a player's own", {.trip = 0.022, .uneven = 0.010, .plays = true}},
    };
    for (uint32_t i = 0; i < sizeof links / sizeof *links; i++) {
        hosted_way way = links[i].way;
        const hosted_played alone = hosted_match(5, way);
        way.early = true;
        const hosted_played with = hosted_match(5, way);
        PURR_CHECK(!alone.wrong && !with.wrong);
        PURR_CHECK(with.known > alone.known);
        printf("    %-20s known %.3f -> %.3f, again %.2f -> %.2f, bytes a tick %.1f -> %.1f, packets %.2f -> %.2f\n", links[i].name,
               alone.known, with.known, alone.again, with.again, alone.bytes, with.bytes, alone.packets, with.packets);
    }
}

// The last datagram a tick goes in has it without what was told before, and does as well as the whole of it: what's lost
// has no tick confirmed later than where nobody is told a thing
PURR_TEST(early_host_a_lost_datagram_costs_no_tick)
{
    static const uint32_t misses[] = {5, 6, 7, 8, 9, 10, 440, 470, 500, 530};
    for (uint32_t i = 0; i < sizeof misses / sizeof *misses; i++) {
        hosted_way way = {.trip = 0.020, .uneven = 0.004, .frame = i % 2 && i < 6 ? 1.0 / 60.0 : 0.0, .bits = true, .busy = true,
                          .misses = misses[i], .spends = i / 2 == 1, .sanitizes = i / 2 == 1};
        const hosted_played alone = hosted_match(11u + i, way);
        way.early = true;
        const hosted_played with = hosted_match(11u + i, way);
        PURR_CHECK(!alone.wrong && !with.wrong);
        PURR_CHECK(with.behind < alone.behind + 0.0005);
        PURR_CHECK(way.frame > 0.0 ? with.known >= alone.known : with.known > alone.known);
        PURR_CHECK(with.bytes < alone.bytes * 1.12);
        printf("    one in %u lost: %.4f ticks behind -> %.4f, known %.3f -> %.3f, bytes a tick %.1f -> %.1f\n", way.misses,
               alone.behind, with.behind, alone.known, with.known, alone.bytes, with.bytes);
    }
}

// Over a connection that brings everything each tick goes once, and so does each input: early where it can, or with its tick
PURR_TEST(early_host_tells_each_input_once_where_nothing_is_lost)
{
    for (uint32_t i = 0; i < 4; i++) {
        hosted_way way = {.trip = 0.020, .uneven = 0.006, .bits = true, .busy = true, .sure = true, .stalls = i % 2,
                          .plays = i / 2};
        const hosted_played alone = hosted_match(23u + i, way);
        way.early = true;
        const hosted_played with = hosted_match(23u + i, way);
        PURR_CHECK(!alone.wrong && !with.wrong);
        PURR_CHECK(with.behind < alone.behind + 0.05);
        PURR_CHECK(with.known > alone.known);
        PURR_CHECK(with.bytes < alone.bytes * 1.15);
        printf("    %s: %.3f ticks behind -> %.3f, known %.3f -> %.3f, bytes a tick %.1f -> %.1f\n", way.stalls ? "at times still" : "sure",
               alone.behind, with.behind, alone.known, with.known, alone.bytes, with.bytes);
    }
}
