#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr/share.h"
#include "purr_test.h"

// Packets between players (purr_session_hear_packets, purr_session_send_packet): what purr/session.h says of
// them, between a host and three players who joined over a loopback. Then other things of such a match's sessions.
typedef struct data_world {
    uint32_t magic;
    uint32_t tick;
    uint32_t players;
    int32_t input[5];
} data_world;

#define DATA_MAGIC 0xDA7A10CAu
enum { DATA_PLAYERS = 4 };

// Types of packets
#define VOICE 0xC0FFEE01u
#define CURSOR 7u
#define NOBODYS 0xFFFFFFFFu

static void data_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt;
    (void)start;
    (void)seed;
    *(data_world *)world = (data_world){.magic = DATA_MAGIC};
}

static void data_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    ((data_world *)world)->tick++;
}

static void data_copy(void *to, const void *from) { memcpy(to, from, sizeof(data_world)); }
static uint64_t data_hash(const void *world) { return purr_hash(world, sizeof(data_world)); }

static uint8_t *data_pack(const void *world, const void *base, const uint8_t *need, uint32_t need_size,
                          bool assets, uint32_t *size)
{
    (void)base;
    (void)need;
    (void)need_size;
    (void)assets;
    *size = sizeof(data_world);
    uint8_t *bytes = malloc(*size);
    if (bytes) memcpy(bytes, world, *size);
    return bytes;
}

static bool data_unpack(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    if (size != sizeof(data_world)) return false;
    memcpy(world, bytes, size);
    return ((data_world *)world)->magic == DATA_MAGIC;
}

static void data_joined(void *world, purr_player_id player) { ((data_world *)world)->players |= 1u << (player.id - 1u); }
static void data_left(void *world, purr_player_id player) { ((data_world *)world)->players &= ~(1u << (player.id - 1u)); }
static void data_input(void *world, purr_player_id player, const void *input) { ((data_world *)world)->input[player.id - 1u] = *(const int32_t *)input; }
static void data_server_input(void *world, const void *input) { ((data_world *)world)->input[DATA_PLAYERS] = *(const int32_t *)input; }
static void data_world_input(const void *world, uint32_t slot, void *input) { *(int32_t *)input = ((const data_world *)world)->input[slot]; }

static uint32_t data_write_input(const void *input, uint8_t *out, uint32_t capacity)
{
    if (capacity < 4u) return 0;
    purr_writer w = {out, capacity, 0, false, false};
    purr_write_u32(&w, (uint32_t)*(const int32_t *)input);
    return w.size;
}

static bool data_read_input(const uint8_t *data, uint32_t size, void *input)
{
    if (size != 4u) return false;
    purr_reader r = {data, size, 0, false};
    *(int32_t *)input = (int32_t)purr_read_u32(&r);
    return true;
}

static const purr_game data_game = {
    .hash = 0xDA7A10C,
    .world_size = sizeof(data_world),
    .input_size = sizeof(int32_t),
    .max_input_bytes = 4,
    .start = data_start,
    .tick = data_tick,
    .copy_world = data_copy,
    .hash_world = data_hash,
    .pack_delta = data_pack,
    .unpack_delta = data_unpack,
    .player_joined = data_joined,
    .player_left = data_left,
    .set_input = data_input,
    .set_server_input = data_server_input,
    .write_input = data_write_input,
    .read_input = data_read_input,
    .world_input = data_world_input,
    .max_players = DATA_PLAYERS,
    .host_migration = true,
};

// What one player's machine heard
typedef struct data_heard {
    uint32_t packets;
    uint32_t from[DATA_PLAYERS + 1]; // By the sender's id
    uint32_t broken;                 // Calls with a sender or a size the header rules out
    purr_player_id sender;           // The last one's
    uint32_t type;
    uint32_t size;
    uint8_t bytes[PURR_PACKET_BYTES];
} data_heard;

static void data_hear(void *user, purr_player_id sender, uint32_t type, const uint8_t *data, uint32_t size)
{
    data_heard *heard = user;
    if (!sender.id || sender.id > DATA_PLAYERS || !data || size > PURR_PACKET_BYTES) {
        heard->broken++;
        return;
    }
    heard->packets++;
    heard->from[sender.id]++;
    heard->sender = sender;
    heard->type = type;
    heard->size = size;
    memcpy(heard->bytes, data, size);
}

// A player's end of the loopback, which counts the bytes that arrive for it:
// a session's own count leaves loopback addresses out.
typedef struct data_wire {
    purr_transport inner;
    uint64_t received;
    bool gone; // The program at this end stopped, without a word
} data_wire;

static void wire_send(void *self, purr_address to, const void *data, uint32_t size)
{
    const data_wire *wire = self;
    if (!wire->gone) wire->inner.send(wire->inner.self, to, data, size);
}

static uint32_t wire_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    data_wire *wire = self;
    const uint32_t size = wire->inner.receive(wire->inner.self, from, data, capacity);
    wire->received += size;
    return size;
}

static void wire_close(void *self)
{
    const data_wire *wire = self;
    if (!wire->gone && wire->inner.close) wire->inner.close(wire->inner.self);
}

// A host and the players who joined it, each a session: [0] hosts.
typedef struct data_match {
    purr_loopback *net;
    purr_session *session[DATA_PLAYERS];
    data_heard heard[DATA_PLAYERS];
    data_wire wire[DATA_PLAYERS];
    double now;
} data_match;

static purr_transport data_end(data_match *m, uint32_t i)
{
    m->wire[i] = (data_wire){.inner = purr_loopback_endpoint(m->net, i + 1u)};
    return (purr_transport){.self = &m->wire[i], .send = wire_send, .receive = wire_receive, .close = wire_close};
}

static void data_run(data_match *m, uint32_t frames)
{
    for (uint32_t frame = 0; frame < frames; frame++) {
        m->now += 0.01;
        purr_loopback_set_time(m->net, m->now);
        for (uint32_t i = 0; i < DATA_PLAYERS; i++) if (m->session[i]) purr_session_update(m->session[i], m->now);
    }
}

static bool data_connected(const purr_session *s)
{
    return purr_session_status_of(s).client.state == PURR_SESSION_CONNECTED;
}

static purr_player_id data_player(const data_match *m, uint32_t i)
{
    return purr_session_status_of(m->session[i]).client.player;
}

// Opens the match with `listening` of its players hearing VOICE from before it started.
static bool data_open(data_match *m, uint32_t seed, uint32_t listening)
{
    memset(m, 0, sizeof *m);
    m->net = purr_loopback_create(seed);
    if (!m->net) return false;
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) {
        m->session[i] = purr_session_create(&(purr_session_desc){.game = &data_game});
        if (!m->session[i]) return false;
        const uint32_t voice = VOICE;
        if (i < listening && !purr_session_hear_packets(m->session[i], &voice, 1, data_hear, &m->heard[i])) return false;
    }
    purr_session_start(m->session[0], NULL, 0);
    if (!purr_session_open(m->session[0], data_end(m, 0))) return false;
    for (uint32_t i = 1; i < DATA_PLAYERS; i++) {
        purr_session_join(m->session[i], data_end(m, i), purr_loopback_address(1), 0);
    }
    data_run(m, 200);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) if (!data_connected(m->session[i])) return false;
    return true;
}

static void data_close(data_match *m)
{
    for (uint32_t i = DATA_PLAYERS; i-- > 0;) purr_session_destroy(m->session[i]);
    purr_loopback_destroy(m->net);
}

PURR_TEST(packets_reach_the_other_players_who_hear_their_type)
{
    data_match m;
    const bool open = data_open(&m, 5121, 3); // The first three hear VOICE
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    const purr_player_id host = data_player(&m, 0), first = data_player(&m, 1);
    PURR_CHECK(host.id && first.id && host.id != first.id);

    // A player who joined sends: the host's player and the other one who hears it get it once, from that player
    const uint8_t hello[5] = {'h', 'e', 'l', 'l', 'o'};
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, hello, sizeof hello) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 1 && m.heard[2].packets == 1);
    PURR_CHECK(m.heard[1].packets == 0 && m.heard[3].packets == 0);
    PURR_CHECK(m.heard[0].sender.id == first.id && m.heard[2].sender.id == first.id && m.heard[0].type == VOICE);
    PURR_CHECK(m.heard[0].size == sizeof hello && memcmp(m.heard[0].bytes, hello, sizeof hello) == 0);
    PURR_CHECK(m.heard[2].size == sizeof hello && memcmp(m.heard[2].bytes, hello, sizeof hello) == 0);

    // The host's own player is a player like the others
    const uint8_t answer[2] = {'o', 'k'};
    PURR_CHECK(purr_session_send_packet(m.session[0], VOICE, NULL, 0, answer, sizeof answer) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 1 && m.heard[1].packets == 1 && m.heard[2].packets == 2 && m.heard[3].packets == 0);
    PURR_CHECK(m.heard[1].sender.id == host.id && m.heard[1].size == sizeof answer);

    // One that hears nothing may send
    PURR_CHECK(purr_session_send_packet(m.session[3], VOICE, NULL, 0, hello, sizeof hello) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 2 && m.heard[1].packets == 2 && m.heard[2].packets == 3 && m.heard[3].packets == 0);

    // Another type is another add-on's: who hears both is told which it is, and nobody else gets it
    const uint32_t both[2] = {CURSOR, VOICE}, cursor = CURSOR;
    PURR_CHECK(purr_session_hear_packets(m.session[0], both, 2, data_hear, &m.heard[0]));
    PURR_CHECK(purr_session_hear_packets(m.session[3], &cursor, 1, data_hear, &m.heard[3]));
    data_run(&m, 10);
    PURR_CHECK(purr_session_send_packet(m.session[1], CURSOR, NULL, 0, answer, 1) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 3 && m.heard[0].type == CURSOR && m.heard[0].size == 1);
    PURR_CHECK(m.heard[3].packets == 1 && m.heard[3].type == CURSOR && m.heard[2].packets == 3);
    PURR_CHECK(purr_session_send_packet(m.session[1], NOBODYS, NULL, 0, answer, 1) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 3 && m.heard[3].packets == 1 && m.heard[2].packets == 3);

    // Hearing none again
    PURR_CHECK(purr_session_hear_packets(m.session[2], NULL, 0, NULL, NULL));
    data_run(&m, 10);
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, hello, sizeof hello) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[2].packets == 3 && m.heard[0].packets == 4);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(m.heard[i].broken == 0 && data_connected(m.session[i]));
    data_close(&m);
}

// ...its own, which no network carries to its server: they go on from there as they're sent, not at the host's next update
PURR_TEST(packets_of_the_host_do_not_wait_for_its_next_update)
{
    data_match m;
    const bool open = data_open(&m, 5127, 3);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    static const uint8_t word[3] = {7, 8, 9};
    PURR_CHECK(purr_session_send_packet(m.session[0], VOICE, NULL, 0, word, sizeof word) == PURR_PACKET_SENT);
    const purr_player_id first = data_player(&m, 1);
    PURR_CHECK(purr_session_send_packet(m.session[0], VOICE, &first, 1, word, sizeof word) == PURR_PACKET_SENT);
    m.now += 0.01;
    purr_loopback_set_time(m.net, m.now);
    for (uint32_t i = 1; i < DATA_PLAYERS; i++) purr_session_update(m.session[i], m.now);
    PURR_CHECK(m.heard[1].packets == 2 && m.heard[2].packets == 1);
    data_run(&m, 5); // Once each, and never the host its own
    PURR_CHECK(m.heard[0].packets == 0 && m.heard[1].packets == 2 && m.heard[2].packets == 1 && m.heard[3].packets == 0);
    data_close(&m);
}

PURR_TEST(packets_go_to_the_players_they_name)
{
    data_match m;
    const bool open = data_open(&m, 5126, DATA_PLAYERS);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    const uint8_t word[3] = {1, 2, 3};
    purr_player_id to[4] = {data_player(&m, 2)};
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, to, 1, word, 3) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[2].packets == 1 && m.heard[0].packets == 0 && m.heard[3].packets == 0);

    // Several: neither the sender, nor nobody, nor a player who isn't there keeps the others from it
    to[0] = data_player(&m, 1);
    to[1] = (purr_player_id){0};
    to[2] = (purr_player_id){900};
    to[3] = data_player(&m, 3);
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, to, 4, word, 3) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[3].packets == 1 && m.heard[1].packets == 0 && m.heard[2].packets == 1 && m.heard[0].packets == 0);

    // An empty list is nobody, never everyone
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, to, 0, word, 3) == PURR_PACKET_SENT);
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, to, 3, word, 3) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 0 && m.heard[2].packets == 1 && m.heard[3].packets == 1);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(m.heard[i].broken == 0 && data_connected(m.session[i]));
    data_close(&m);
}

PURR_TEST(packets_are_512_bytes_at_most_from_a_player_in_a_match)
{
    data_match m;
    const bool open = data_open(&m, 5122, 2);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    uint8_t bytes[PURR_PACKET_BYTES + 1u];
    for (uint32_t i = 0; i < sizeof bytes; i++) bytes[i] = (uint8_t)(i * 7u + 3u);
    PURR_CHECK(purr_session_send_packet(NULL, VOICE, NULL, 0, bytes, 1) == PURR_PACKET_NO_MATCH);
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, bytes, sizeof bytes) == PURR_PACKET_TOO_BIG);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 0);

    // One of a type that says nothing more, and the largest, which arrives whole
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, NULL, 0) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 1 && m.heard[0].size == 0);
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, bytes, PURR_PACKET_BYTES) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 2 && m.heard[0].size == PURR_PACKET_BYTES);
    PURR_CHECK(memcmp(m.heard[0].bytes, bytes, PURR_PACKET_BYTES) == 0);

    // The most types a machine hears, and one more, which changes nothing
    uint32_t types[PURR_PACKET_TYPES + 1u];
    for (uint32_t i = 0; i <= PURR_PACKET_TYPES; i++) types[i] = 100u + i;
    PURR_CHECK(!purr_session_hear_packets(m.session[0], types, PURR_PACKET_TYPES + 1u, data_hear, &m.heard[0]));
    types[PURR_PACKET_TYPES - 1u] = VOICE;
    PURR_CHECK(purr_session_hear_packets(m.session[0], types, PURR_PACKET_TYPES, data_hear, &m.heard[0]));
    data_run(&m, 10);
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, bytes, 4) == PURR_PACKET_SENT);
    PURR_CHECK(purr_session_send_packet(m.session[1], 100u, NULL, 0, bytes, 5) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].packets == 4);

    // In no match, and still joining one
    purr_session_leave(m.session[1]);
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, bytes, 4) == PURR_PACKET_NO_MATCH);
    purr_session_join(m.session[1], purr_loopback_endpoint(m.net, 2), purr_loopback_address(1), m.now);
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, bytes, 4) == PURR_PACKET_NO_MATCH);
    data_run(&m, 200);
    // What a machine hears is its session's: it goes on in the match joined again
    PURR_CHECK(purr_session_send_packet(m.session[0], VOICE, NULL, 0, bytes, 3) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[1].packets == 1 && m.heard[1].size == 3 && m.heard[0].broken == 0 && m.heard[1].broken == 0);
    data_close(&m);
}

// Frames of ten milliseconds, each with `each` packets of each of `types` types: how many of the first type went
static uint32_t packets_for(data_match *m, const uint32_t frames, const uint32_t types, const uint32_t each, purr_packet_result *refused)
{
    uint32_t sent = 0;
    const uint8_t word[2] = {1, 2};
    for (uint32_t frame = 0; frame < frames; frame++) {
        for (uint32_t i = 0; i < types * each; i++) {
            const purr_packet_result result = purr_session_send_packet(m->session[1], VOICE + i % types, NULL, 0, word, 2);
            if (result != PURR_PACKET_SENT) *refused = result;
            else if (i % types == 0) sent++;
        }
        data_run(m, 1);
    }
    return sent;
}

PURR_TEST(packets_go_60_times_a_second_of_a_type_and_say_when_they_cannot)
{
    data_match m;
    const bool open = data_open(&m, 5123, 3);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    const purr_player_id host = data_player(&m, 0), first = data_player(&m, 1);
    const uint8_t word[2] = {1, 2};

    // A burst of 15 from one that was quiet, and the next is refused where it's sent: all that went arrives
    for (uint32_t i = 0; i < 15; i++) PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, word, 2) == PURR_PACKET_SENT);
    PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, word, 2) == PURR_PACKET_TOO_OFTEN);
    // ...which holds no other type of this machine's up, and nobody else's of this one
    PURR_CHECK(purr_session_send_packet(m.session[1], CURSOR, NULL, 0, word, 2) == PURR_PACKET_SENT);
    PURR_CHECK(purr_session_send_packet(m.session[0], VOICE, NULL, 0, word, 2) == PURR_PACKET_SENT);
    data_run(&m, 10);
    PURR_CHECK(m.heard[0].from[first.id] == 15 && m.heard[2].from[first.id] == 15 && m.heard[2].from[host.id] == 1);

    // Two a frame are 200 a second: 60 of them go, once the burst is spent, and every one that went arrives
    purr_packet_result refused = PURR_PACKET_SENT;
    packets_for(&m, 100, 1, 2, &refused);
    const uint32_t before = m.heard[2].from[first.id];
    const uint32_t sent = packets_for(&m, 100, 1, 2, &refused);
    data_run(&m, 5);
    PURR_CHECK(refused == PURR_PACKET_TOO_OFTEN);
    PURR_CHECK(sent >= 59 && sent <= 61);
    PURR_CHECK(m.heard[2].from[first.id] - before >= sent && m.heard[2].from[first.id] - before <= sent + 2);

    // Eight types at their most are 480 a second: 240 of all of them go, and the server passes on what went
    data_run(&m, 200);
    refused = PURR_PACKET_SENT;
    packets_for(&m, 200, 8, 1, &refused);
    PURR_CHECK(refused == PURR_PACKET_TOO_MANY);

    // The player who hears nothing is sent none of it
    const uint64_t loud_before = m.wire[3].received;
    data_run(&m, 200);
    const uint64_t quiet = m.wire[3].received - loud_before, talk_before = m.wire[3].received;
    packets_for(&m, 200, 1, 1, &refused);
    PURR_CHECK(quiet > 0 && m.wire[3].received - talk_before < quiet + 512u && m.heard[3].packets == 0);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(m.heard[i].broken == 0 && data_connected(m.session[i]));
    data_close(&m);
}

PURR_TEST(packets_go_on_in_a_match_another_machine_took_over)
{
    PURR_CHECK(purr_session_generation(NULL) == 0);
    data_match m;
    const bool open = data_open(&m, 5124, 3);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    purr_session_set_room(m.session[0], "ABCDEF", "key");
    data_run(&m, 20);
    // Nothing but another match changes a session's number of it
    uint64_t generation[DATA_PLAYERS];
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) generation[i] = purr_session_generation(m.session[i]);
    data_run(&m, 50);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(generation[i] && purr_session_generation(m.session[i]) == generation[i]);
    purr_session_destroy(m.session[3]);
    m.session[3] = NULL;
    purr_session_leave(m.session[0]);
    purr_session *left = m.session[0];
    m.session[0] = NULL;
    data_run(&m, 10);
    char code[PURR_ROOM_CODE_LENGTH + 1], key[PURR_ROOM_KEY_LENGTH + 1];
    const bool migrating = purr_session_migrating(m.session[1], code, key) && purr_session_migrating(m.session[2], code, key);
    PURR_CHECK(migrating);
    if (migrating) {
        purr_session_take_over(m.session[1], purr_loopback_endpoint(m.net, 5), m.now);
        purr_session_join(m.session[2], purr_loopback_endpoint(m.net, 3), purr_loopback_address(5), m.now);
        data_run(&m, 200);
        PURR_CHECK(purr_session_status_of(m.session[1]).server);
        for (uint32_t i = 1; i < 3; i++) PURR_CHECK(purr_session_generation(m.session[i]) != generation[i]);
        const uint8_t still[3] = {1, 2, 3};
        PURR_CHECK(purr_session_send_packet(m.session[1], VOICE, NULL, 0, still, sizeof still) == PURR_PACKET_SENT);
        PURR_CHECK(purr_session_send_packet(m.session[2], VOICE, NULL, 0, still, 2) == PURR_PACKET_SENT);
        data_run(&m, 10);
        PURR_CHECK(m.heard[2].packets == 1 && m.heard[2].size == 3 && m.heard[2].sender.id == data_player(&m, 1).id);
        PURR_CHECK(m.heard[1].packets == 1 && m.heard[1].size == 2 && m.heard[1].sender.id == data_player(&m, 2).id);
    }
    const uint64_t taken = purr_session_generation(m.session[1]);
    purr_session_start(m.session[1], NULL, m.now); // A match of its own is another one again
    PURR_CHECK(purr_session_generation(m.session[1]) != taken);
    purr_session_destroy(left);
    data_close(&m);
}

// What a machine hears is said again and again, so a network that loses datagrams keeps nobody deaf
PURR_TEST(packets_are_heard_on_a_network_that_loses_some)
{
    data_match m;
    const bool open = data_open(&m, 5127, 0);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    purr_loopback_set_conditions(m.net, (purr_net_conditions){.latency = 0.03, .jitter = 0.02, .loss = 0.2});
    const uint32_t voice = VOICE;
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(purr_session_hear_packets(m.session[i], &voice, 1, data_hear, &m.heard[i]));
    data_run(&m, 300);
    purr_packet_result refused = PURR_PACKET_SENT;
    const uint32_t before = m.heard[2].packets, sent = packets_for(&m, 1000, 1, 1, &refused);
    data_run(&m, 20);
    // Two hops that lose a fifth each leave 64 of a hundred, less the moments the server took one for gone
    const uint32_t came = m.heard[2].packets - before;
    PURR_CHECK(sent > 590 && came > sent / 2u && came < sent * 3u / 4u);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(m.heard[i].broken == 0);
    data_close(&m);
}

static bool status_is(const purr_session *s, const purr_session_state state, const purr_disconnect_reason reason,
                      const char *message)
{
    const purr_session_status status = purr_session_status_of(s);
    return status.client.state == state && status.client.reason == reason && strcmp(status.client.message, message) == 0;
}

// A session's status says why its last match ended and what was said with it, from its Disconnected until it is in
// a match again. The event says it once, to whoever takes events; the status is what a program reads afterwards (the
// embedded host's purr_embed_status, which a Unity script reads), and the client that knew is gone with the match.
PURR_TEST(session_status_says_why_its_last_match_ended_until_the_next)
{
    data_match m;
    const bool open = data_open(&m, 5125, 0);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(status_is(m.session[i], PURR_SESSION_CONNECTED, PURR_DISCONNECT_LEFT, ""));
    purr_session_event event;
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) while (purr_session_next_event(m.session[i], &event)) {}

    // Kicked: the host's message, in the event and in the status, which taking the event leaves as it is
    purr_session_kick(m.session[0], data_player(&m, 1), "Out you go.");
    data_run(&m, 100);
    PURR_CHECK(status_is(m.session[1], PURR_SESSION_OFFLINE, PURR_DISCONNECT_KICKED, "Out you go."));
    bool heard = false;
    while (purr_session_next_event(m.session[1], &event)) {
        heard = heard || (event.kind == PURR_SESSION_DISCONNECTED_EVENT && event.reason == PURR_DISCONNECT_KICKED &&
                          strcmp(event.message, "Out you go.") == 0);
    }
    PURR_CHECK(heard);
    data_run(&m, 10);
    PURR_CHECK(status_is(m.session[1], PURR_SESSION_OFFLINE, PURR_DISCONNECT_KICKED, "Out you go."));
    // A match of its own is not one that ended...
    purr_session_start(m.session[1], NULL, m.now);
    data_run(&m, 10);
    PURR_CHECK(status_is(m.session[1], PURR_SESSION_CONNECTED, PURR_DISCONNECT_LEFT, ""));
    // ...and leaving it says Left, with nothing of the kick before
    purr_session_leave(m.session[1]);
    PURR_CHECK(status_is(m.session[1], PURR_SESSION_OFFLINE, PURR_DISCONNECT_LEFT, ""));

    // A network that failed, in its host's words; and none of them once it joins again
    purr_session_fail_message(m.session[2], PURR_DISCONNECT_FAILED, "Nobody answers at nowhere: check the address.");
    PURR_CHECK(status_is(m.session[2], PURR_SESSION_OFFLINE, PURR_DISCONNECT_FAILED, "Nobody answers at nowhere: check the address."));
    purr_session_fail(m.session[2], PURR_DISCONNECT_TIMED_OUT); // In no match: the same call, with no words
    PURR_CHECK(status_is(m.session[2], PURR_SESSION_OFFLINE, PURR_DISCONNECT_TIMED_OUT, ""));
    purr_session_join(m.session[2], purr_loopback_endpoint(m.net, 3), purr_loopback_address(1), m.now);
    PURR_CHECK(status_is(m.session[2], PURR_SESSION_CONNECTING, PURR_DISCONNECT_LEFT, ""));
    data_run(&m, 200);
    PURR_CHECK(status_is(m.session[2], PURR_SESSION_CONNECTED, PURR_DISCONNECT_LEFT, ""));

    // The host ends the match: every player left in it reads that, and the host too
    purr_session_end(m.session[0]);
    data_run(&m, 100);
    PURR_CHECK(status_is(m.session[0], PURR_SESSION_OFFLINE, PURR_DISCONNECT_ENDED, ""));
    PURR_CHECK(status_is(m.session[2], PURR_SESSION_OFFLINE, PURR_DISCONNECT_ENDED, ""));
    PURR_CHECK(status_is(m.session[3], PURR_SESSION_OFFLINE, PURR_DISCONNECT_ENDED, ""));
    data_close(&m);
}

// The development tools' messages (purr_session_share): off until asked for, then whole, once and in order each way,
// on a network that loses datagrams, and with the server alone.
static bool share_message(uint32_t n, uint32_t size, uint8_t **out)
{
    uint8_t *bytes = malloc(size);
    if (!bytes) return false;
    for (uint32_t i = 0; i < size; i++) bytes[i] = (uint8_t)(i * 31u + (i >> 8) + n);
    *out = bytes;
    return true;
}

static bool share_came(data_match *m, uint32_t i, uint32_t from, uint32_t n, uint32_t size)
{
    uint32_t player = 99u, had = 0;
    const uint8_t *bytes = purr_session_share_next(m->session[i], &player, &had);
    uint8_t *expected = NULL;
    const bool same = share_message(n, size, &expected) && bytes && player == from && had == size
        && memcmp(bytes, expected, size) == 0;
    free(expected);
    return same;
}

PURR_TEST(share_messages_arrive_whole_and_in_order_each_way_on_a_lossy_network)
{
    data_match m;
    const bool open = data_open(&m, 5130, 0);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    const uint32_t first = data_player(&m, 1).id, second = data_player(&m, 2).id;
    uint32_t players[DATA_PLAYERS], player, size;
    const uint8_t word[3] = {'a', 'b', 'c'};

    // Off: nobody to say anything to, and nothing heard
    PURR_CHECK(purr_session_share_peers(m.session[0], players, DATA_PLAYERS) == 0);
    PURR_CHECK(!purr_session_share_send(m.session[0], first, word, 3));
    PURR_CHECK(!purr_session_share_send(m.session[1], 0, word, 3));
    for (uint32_t i = 0; i < DATA_PLAYERS - 1u; i++) purr_session_share(m.session[i], true); // ...and the last leaves it off
    PURR_CHECK(purr_session_share_peers(m.session[0], players, DATA_PLAYERS) == 3);
    PURR_CHECK(purr_session_share_peers(m.session[1], players, DATA_PLAYERS) == 0);

    // The host's own player is no other machine, a client has its server alone, and an answer is small
    PURR_CHECK(!purr_session_share_send(m.session[0], data_player(&m, 0).id, word, 3));
    PURR_CHECK(!purr_session_share_send(m.session[0], 0, word, 3));
    PURR_CHECK(!purr_session_share_send(m.session[1], second, word, 3));
    PURR_CHECK(!purr_session_share_send(m.session[1], 0, word, 0));

    purr_loopback_set_conditions(m.net, (purr_net_conditions){.latency = 0.03, .jitter = 0.02, .loss = 0.1});
    const uint32_t sizes[4] = {1, 200000, 5000, 3};
    uint8_t *sent[4] = {0};
    for (uint32_t i = 0; i < 4; i++) {
        PURR_CHECK(share_message(i, sizes[i], &sent[i]));
        PURR_CHECK(purr_session_share_send(m.session[0], first, sent[i], sizes[i]));
    }
    PURR_CHECK(!purr_session_share_send(m.session[1], 0, sent[1], PURR_SHARE_ANSWER_BYTES + 1u));
    PURR_CHECK(purr_session_share_send(m.session[1], 0, sent[1], PURR_SHARE_ANSWER_BYTES));
    PURR_CHECK(purr_session_share_send(m.session[2], 0, sent[2], 7));
    PURR_CHECK(purr_session_share_waits(m.session[0], first) && !purr_session_share_waits(m.session[0], second));
    data_run(&m, 1500);
    PURR_CHECK(!purr_session_share_waits(m.session[0], first) && !purr_session_share_waits(m.session[1], 0));
    for (uint32_t i = 0; i < 4; i++) PURR_CHECK(share_came(&m, 1, 0, i, sizes[i]));
    PURR_CHECK(!purr_session_share_next(m.session[1], &player, &size));
    PURR_CHECK(!purr_session_share_next(m.session[2], &player, &size));
    PURR_CHECK(!purr_session_share_next(m.session[3], &player, &size));
    const bool ordered = first < second; // The host reads them by player
    PURR_CHECK(share_came(&m, 0, ordered ? first : second, ordered ? 1 : 2, ordered ? PURR_SHARE_ANSWER_BYTES : 7));
    PURR_CHECK(share_came(&m, 0, ordered ? second : first, ordered ? 2 : 1, ordered ? 7 : PURR_SHARE_ANSWER_BYTES));
    PURR_CHECK(!purr_session_share_next(m.session[0], &player, &size));

    // What was on its way to a machine that joins again is gone, and its new connection starts clean
    purr_loopback_set_conditions(m.net, (purr_net_conditions){0});
    PURR_CHECK(purr_session_share_send(m.session[0], first, sent[1], sizes[1]));
    data_run(&m, 2);
    purr_session_leave(m.session[1]);
    data_run(&m, 20);
    purr_session_join(m.session[1], purr_loopback_endpoint(m.net, 2), purr_loopback_address(1), m.now);
    data_run(&m, 100);
    const uint32_t again = data_player(&m, 1).id;
    PURR_CHECK(!purr_session_share_next(m.session[1], &player, &size));
    PURR_CHECK(purr_session_share_send(m.session[0], again, sent[2], sizes[2]));
    data_run(&m, 50);
    PURR_CHECK(share_came(&m, 1, 0, 2, sizes[2]));

    for (uint32_t i = 0; i < 4; i++) free(sent[i]);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(data_connected(m.session[i]));
    data_close(&m);
}

// A session in the place of player `i`'s, as the same match in a program that took over from its own: the old one
// stops where it is, and the new one has what purr_session_carry said and the network's end.
static bool carry_on(data_match *m, uint32_t i, const purr_game *game)
{
    const uint32_t room = purr_session_carry(m->session[i], NULL, 0);
    uint8_t *bytes = malloc(room + 1u);
    const uint32_t size = bytes ? purr_session_carry(m->session[i], bytes, room) : 0u;
    purr_session *next = purr_session_create(&(purr_session_desc){.game = game});
    if (!next || !size || size > room) return false;
    const void *world = purr_session_server_world(m->session[i]);
    data_world kept = world ? *(const data_world *)world : (data_world){0};
    m->wire[i].gone = true;
    purr_session_share(next, true);
    bool ok = !purr_session_carried(next, bytes, size - 1u) && purr_session_carried(next, bytes, size);
    free(bytes);
    purr_session_destroy(m->session[i]);
    m->session[i] = next;
    if (world) {
        purr_session_start_from(next, &kept, (purr_player_set){0}, m->now);
        ok = ok && purr_session_open(next, data_end(m, i));
    } else {
        purr_session_join(next, data_end(m, i), purr_loopback_address(1), m->now);
    }
    return ok;
}

PURR_TEST(a_match_carried_to_its_next_program_keeps_its_players)
{
    purr_game next = data_game; // The next build: its simulation isn't the one before's
    next.hash++;
    data_match m;
    const bool open = data_open(&m, 5131, 0);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) purr_session_share(m.session[i], true);
    data_run(&m, 5);
    uint32_t ids[DATA_PLAYERS];
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) ids[i] = data_player(&m, i).id;
    const uint32_t tick = ((const data_world *)purr_session_server_world(m.session[0]))->tick;

    // One is ahead of the host: the old build neither refuses it nor sends it out of the match
    PURR_CHECK(carry_on(&m, 1, &next));
    data_run(&m, 30);
    PURR_CHECK(purr_session_status_of(m.session[1]).client.state == PURR_SESSION_CONNECTING);
    PURR_CHECK(((const data_world *)purr_session_server_world(m.session[0]))->players == 0xFu);
    // ...nor lets it go as one gone quiet, however long another machine takes: it asked all along
    const double asked = m.now;
    while (m.now < asked + 7.0) data_run(&m, 1);
    PURR_CHECK(((const data_world *)purr_session_server_world(m.session[0]))->players == 0xFu);
    purr_session_join(m.session[1], data_end(&m, 1), purr_loopback_address(1), m.now);
    PURR_CHECK(carry_on(&m, 0, &next));
    data_run(&m, 30);
    PURR_CHECK(carry_on(&m, 2, &next));
    data_run(&m, 100);
    for (uint32_t i = 0; i < 3; i++) {
        PURR_CHECK(data_connected(m.session[i]));
        PURR_CHECK(data_player(&m, i).id == ids[i]);
    }
    const data_world *world = purr_session_server_world(m.session[0]);
    PURR_CHECK(world && world->tick > tick + 60u && world->players == 0xFu);
    // The one that never came back is gone once it has been quiet too long
    data_run(&m, 3500);
    world = purr_session_server_world(m.session[0]);
    PURR_CHECK(world && world->players == (0xFu & ~(1u << (ids[3] - 1u))));
    PURR_CHECK(!data_connected(m.session[3]));
    data_close(&m);
}

// The host's edits in every tool of its match (purr/share.h), each tool here only noting what it is told.
typedef struct share_tool {
    purr_share *x;
    uint32_t count[PURR_SHARE_WARN + 1u];
    char note[512], warn[512], build[PURR_SHARE_IDENTITY + 1u];
    uint32_t build_size;
    char runs[PURR_SHARE_IDENTITY + 1u]; // What its edits are changes of
} share_tool;

static void share_run(data_match *m, share_tool tools[DATA_PLAYERS], uint32_t frames)
{
    for (uint32_t frame = 0; frame < frames; frame++) {
        data_run(m, 1);
        for (uint32_t i = 0; i < DATA_PLAYERS; i++) {
            share_tool *t = &tools[i];
            if (!t->x) continue;
            purr_share_update(t->x, m->session[i], m->now);
            const uint8_t *bytes;
            uint32_t size;
            purr_share_event event;
            while ((event = purr_share_next(t->x, &bytes, &size)) != 0) {
                t->count[event]++;
                char *line = event == PURR_SHARE_NOTE ? t->note : event == PURR_SHARE_WARN ? t->warn : NULL;
                if (line) snprintf(line, sizeof t->note, "%.*s", (int)size, (const char *)bytes);
                if (event == PURR_SHARE_HOLD || event == PURR_SHARE_SWAP) memcpy(t->runs, bytes, PURR_SHARE_IDENTITY);
                if (event != PURR_SHARE_BUILD) continue;
                memcpy(t->build, bytes, PURR_SHARE_IDENTITY);
                t->build_size = size;
            }
        }
    }
}

// An edit whose simulation is `letter` all along, with a few bytes to make it from
static void share_offer(share_tool *t, char letter)
{
    uint8_t edit[2u * PURR_SHARE_IDENTITY + 5u];
    memset(edit, letter, PURR_SHARE_IDENTITY);
    memset(edit + PURR_SHARE_IDENTITY, '-', PURR_SHARE_IDENTITY);
    memcpy(edit + 2u * PURR_SHARE_IDENTITY, "bytes", 5);
    PURR_CHECK(!purr_share_say(t->x, PURR_SHARE_OFFER, edit, sizeof edit)); // A change of another build than runs
    memcpy(edit + PURR_SHARE_IDENTITY, t->runs, PURR_SHARE_IDENTITY);
    PURR_CHECK(purr_share_say(t->x, PURR_SHARE_OFFER, edit, sizeof edit));
}

static bool share_ready(share_tool *t)
{
    return purr_share_say(t->x, PURR_SHARE_READY, (const uint8_t *)t->build, PURR_SHARE_IDENTITY);
}

static void share_close(data_match *m, share_tool tools[DATA_PLAYERS])
{
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) purr_share_free(tools[i].x);
    data_close(m);
}

PURR_TEST(an_edit_is_asked_about_once_and_goes_in_when_every_machine_has_it)
{
    data_match m;
    share_tool t[DATA_PLAYERS] = {0};
    const bool open = data_open(&m, 5140, 0);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    t[0].x = purr_share_create("host", PURR_SHARE_UNASKED);
    t[1].x = purr_share_create("one", PURR_SHARE_UNASKED);
    t[2].x = purr_share_create("two", PURR_SHARE_YES); // Always, in this project
    t[3].x = purr_share_create("host", PURR_SHARE_UNASKED); // Another game of the host's own tool
    share_run(&m, t, 30);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(t[i].count[PURR_SHARE_HOLD] == 1 && t[i].count[PURR_SHARE_ASK] == 0);
    PURR_CHECK(!share_ready(&t[1]));

    share_offer(&t[0], 'a');
    share_run(&m, t, 30);
    PURR_CHECK(t[1].count[PURR_SHARE_ASK] == 1 && t[2].count[PURR_SHARE_ASK] == 0 && t[3].count[PURR_SHARE_ASK] == 0);
    PURR_CHECK(strcmp(t[0].note, "waiting for Player 2 to accept your edits") == 0);
    PURR_CHECK(t[1].count[PURR_SHARE_BUILD] + t[2].count[PURR_SHARE_BUILD] + t[3].count[PURR_SHARE_BUILD] == 0);
    purr_share_say(t[1].x, PURR_SHARE_ACCEPT, NULL, 0);
    share_run(&m, t, 30);
    for (uint32_t i = 1; i < DATA_PLAYERS; i++) PURR_CHECK(t[i].count[PURR_SHARE_BUILD] == 1 && t[i].build[0] == 'a');
    PURR_CHECK(t[1].build_size == PURR_SHARE_IDENTITY + 5u && t[3].build_size == PURR_SHARE_IDENTITY);
    PURR_CHECK(share_ready(&t[1]) && share_ready(&t[3]));
    share_run(&m, t, 30);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(t[i].count[PURR_SHARE_SWAP] == 0);
    PURR_CHECK(share_ready(&t[2]));
    share_run(&m, t, 30);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) {
        PURR_CHECK(t[i].count[PURR_SHARE_SWAP] == 1);
        PURR_CHECK(purr_share_say(t[i].x, PURR_SHARE_APPLIED, NULL, 0));
    }
    share_run(&m, t, 30);

    // The next asks nobody. One saved while the others build takes its place, and the same again is no edit.
    share_offer(&t[0], 'a');
    share_run(&m, t, 30);
    PURR_CHECK(t[1].count[PURR_SHARE_BUILD] == 1);
    share_offer(&t[0], 'b');
    share_run(&m, t, 30);
    PURR_CHECK(t[1].count[PURR_SHARE_BUILD] == 2 && t[1].build[0] == 'b');
    share_offer(&t[0], 'c');
    const share_tool late = t[2];
    share_run(&m, t, 30);
    PURR_CHECK(t[1].count[PURR_SHARE_DROP] == 1 && t[1].count[PURR_SHARE_BUILD] == 3 && t[1].build[0] == 'c');
    PURR_CHECK(!purr_share_say(t[2].x, PURR_SHARE_READY, (const uint8_t *)late.build, PURR_SHARE_IDENTITY)); // Of 'b'
    for (uint32_t i = 1; i < DATA_PLAYERS; i++) PURR_CHECK(share_ready(&t[i]));
    share_run(&m, t, 30);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) {
        PURR_CHECK(t[i].count[PURR_SHARE_SWAP] == 2 && t[i].count[PURR_SHARE_WARN] == 0);
        purr_share_say(t[i].x, PURR_SHARE_APPLIED, NULL, 0);
    }
    PURR_CHECK(t[1].count[PURR_SHARE_ASK] == 1);

    // Out of the match, each takes its project's builds again
    share_run(&m, t, 10);
    purr_session_end(m.session[0]);
    share_run(&m, t, 50);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(t[i].count[PURR_SHARE_RELEASE] == 1);
    share_close(&m, t);
}

// A page begins again with every build it takes in, and can be out of the match before the host's tool has met the new one:
// told all the same, or it would go on with the host's build
PURR_TEST(a_tool_hears_that_its_match_is_over_though_it_never_held)
{
    data_match m;
    const bool open = data_open(&m, 5150, 0);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    share_tool t[DATA_PLAYERS] = {0};
    t[1].x = purr_share_create("machine 1", PURR_SHARE_YES); // The host has none, so nobody answers
    share_run(&m, t, 30);
    PURR_CHECK(t[1].count[PURR_SHARE_HOLD] == 0 && t[1].count[PURR_SHARE_RELEASE] == 0);
    purr_session_leave(m.session[1]);
    share_run(&m, t, 30);
    PURR_CHECK(t[1].count[PURR_SHARE_HOLD] == 0 && t[1].count[PURR_SHARE_RELEASE] == 1);
    // ...and before its tool had said a word
    t[2].x = purr_share_create("machine 2", PURR_SHARE_UNASKED);
    purr_session_leave(m.session[2]);
    share_run(&m, t, 30);
    for (uint32_t i = 1; i < 3u; i++) PURR_CHECK(t[i].count[PURR_SHARE_HOLD] == 0 && t[i].count[PURR_SHARE_RELEASE] == 1);
    share_close(&m, t);
}

// The same between a match and its tool's program, as lines (purr_share_next_line)
static const char *share_line(data_match *m, purr_share *x, const uint32_t i, const uint32_t frames)
{
    const char *line = NULL;
    for (uint32_t frame = 0; frame < frames && !line; frame++) {
        data_run(m, 1);
        purr_share_update(x, m->session[i], m->now);
        line = purr_share_next_line(x);
    }
    return line ? line : "";
}

PURR_TEST(an_edit_goes_as_lines_between_a_match_and_its_tool)
{
    data_match m;
    share_tool t[DATA_PLAYERS] = {0};
    const bool open = data_open(&m, 5143, 0);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    purr_session_leave(m.session[2]);
    purr_session_leave(m.session[3]);
    purr_share *x = purr_share_create("one", PURR_SHARE_UNASKED);
    t[0].x = purr_share_create("host", PURR_SHARE_UNASKED);
    for (uint32_t i = 0; i < 60; i++) {
        purr_share_update(x, m.session[1], m.now);
        share_run(&m, t, 1);
    }
    char runs[PURR_SHARE_IDENTITY + 1u] = "", edit[PURR_SHARE_IDENTITY + 1u] = "", want[256], line[256];
    memset(edit, 'a', PURR_SHARE_IDENTITY);
    memcpy(runs, t[0].runs, PURR_SHARE_IDENTITY);
    snprintf(want, sizeof want, "hold\t%s\tguest", runs);
    PURR_CHECK(strcmp(share_line(&m, x, 1, 1), want) == 0);
    share_offer(&t[0], 'a');
    share_run(&m, t, 10);
    PURR_CHECK(strcmp(share_line(&m, x, 1, 20), "ask") == 0);
    PURR_CHECK(purr_share_take_line(x, "say\taccept"));
    PURR_CHECK(!purr_share_take_line(x, "say\taccepted") && !purr_share_take_line(x, "accept") && !purr_share_take_line(x, "say\tready\tb"));
    for (uint32_t i = 0; i < 20; i++) {
        share_run(&m, t, 1);
        purr_share_update(x, m.session[1], m.now);
    }
    snprintf(want, sizeof want, "build\t%s\tYnl0ZXM=", edit);
    PURR_CHECK(strcmp(share_line(&m, x, 1, 20), want) == 0);
    PURR_CHECK(strcmp(share_line(&m, x, 1, 1), "note\tbuilding the host's edit") == 0);
    PURR_CHECK(purr_share_take_line(x, "say\tfailed\tline 1\vline 2"));
    snprintf(want, sizeof want, "drop\t%s", edit);
    PURR_CHECK(strcmp(share_line(&m, x, 1, 1), want) == 0);
    PURR_CHECK(strstr(share_line(&m, x, 1, 1), "warn\tthe host's edit isn't taken in") != NULL);
    share_run(&m, t, 20);
    PURR_CHECK(strstr(t[0].warn, "Player 2 can't take it: line 1\vline 2") != NULL);

    // What a tool offers: taken or not, it's told
    snprintf(line, sizeof line, "say\toffer\t%s\t%s\t", runs, runs);
    PURR_CHECK(purr_share_take_line(x, line) && strcmp(share_line(&m, x, 1, 1), "said\t0") == 0); // The host's alone go in
    PURR_CHECK(purr_share_take_line(t[0].x, line) && strcmp(purr_share_next_line(t[0].x), "said\t1") == 0);
    PURR_CHECK(!purr_share_take_line(t[0].x, "say\toffer\tshort\tshort\t"));
    strcat(line, "Ynl0ZX*=");
    PURR_CHECK(!purr_share_take_line(t[0].x, line) && !purr_share_next_line(t[0].x));
    purr_share_free(x);
    share_close(&m, t);
}

PURR_TEST(bytes_are_the_same_after_they_were_text)
{
    uint8_t bytes[260];
    for (uint32_t i = 0; i < sizeof bytes; i++) bytes[i] = (uint8_t)(i * 7u + 3u);
    for (uint32_t size = 0; size <= sizeof bytes; size++) {
        char *text = purr_share_text_of(bytes, size);
        uint32_t back = 0;
        uint8_t *same = purr_share_bytes_of(text, &back);
        PURR_CHECK(same && back == size && memcmp(same, bytes, size) == 0);
        free(same);
        free(text);
    }
    uint32_t size;
    PURR_CHECK(!purr_share_bytes_of("abc", &size) && !purr_share_bytes_of("ab\tc", &size));
}

// An editor on a busy machine starts its tool seconds after its game joined: that's no built game, and nobody hears it is one
PURR_TEST(an_edit_waits_for_a_player_whose_tool_starts_late)
{
    data_match m;
    share_tool t[DATA_PLAYERS] = {0};
    const bool open = data_open(&m, 5142, 0);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    for (uint32_t i = 0; i < 3; i++) t[i].x = purr_share_create(i ? "one" : "host", PURR_SHARE_YES);
    share_run(&m, t, 30);
    share_offer(&t[0], 'a');
    share_run(&m, t, 200);
    PURR_CHECK(t[0].count[PURR_SHARE_NOTE] == 0); // As long as one usually takes, there's nothing to say
    share_run(&m, t, 600);
    PURR_CHECK(strcmp(t[0].note, "waiting to hear whether Player 4 can take edits") == 0 && t[0].count[PURR_SHARE_NOTE] == 1);
    t[3].x = purr_share_create("late", PURR_SHARE_YES);
    share_run(&m, t, 50);
    for (uint32_t i = 1; i < DATA_PLAYERS; i++) PURR_CHECK(t[i].count[PURR_SHARE_BUILD] == 1);
    for (uint32_t i = 0; i < DATA_PLAYERS; i++) PURR_CHECK(t[i].count[PURR_SHARE_WARN] == 0);
    share_close(&m, t);
}

PURR_TEST(an_edit_waits_for_a_player_who_cannot_take_it_and_one_that_fails_changes_nothing)
{
    data_match m;
    share_tool t[DATA_PLAYERS] = {0};
    const bool open = data_open(&m, 5141, 0);
    PURR_CHECK(open);
    if (!open) { data_close(&m); return; }
    t[0].x = purr_share_create("host", PURR_SHARE_UNASKED);
    t[1].x = purr_share_create("one", PURR_SHARE_UNASKED);
    t[2].x = purr_share_create("two", PURR_SHARE_YES); // ...and the last runs a built game
    share_run(&m, t, 30);
    share_offer(&t[0], 'a');
    share_run(&m, t, 400);
    PURR_CHECK(t[0].count[PURR_SHARE_WARN] == 0); // Its tool may only be slow to start (below)
    share_run(&m, t, 1700);
    PURR_CHECK(strstr(t[0].warn, "Player 4 can't take edits") != NULL && t[0].count[PURR_SHARE_WARN] == 1);
    PURR_CHECK(t[1].count[PURR_SHARE_ASK] == 1);
    purr_share_say(t[1].x, PURR_SHARE_DECLINE, NULL, 0);
    purr_session_leave(m.session[3]);
    share_run(&m, t, 50);
    PURR_CHECK(strstr(t[0].warn, "Player 2 said no to your edits") != NULL && t[2].count[PURR_SHARE_BUILD] == 0);

    // Said yes after all: it goes, and one of them can't build it
    purr_share_say(t[1].x, PURR_SHARE_ACCEPT, NULL, 0);
    share_run(&m, t, 30);
    PURR_CHECK(t[1].count[PURR_SHARE_BUILD] == 1 && t[2].count[PURR_SHARE_BUILD] == 1);
    PURR_CHECK(share_ready(&t[2]));
    PURR_CHECK(purr_share_say(t[1].x, PURR_SHARE_FAILED, (const uint8_t *)"no such file", 12));
    share_run(&m, t, 30);
    PURR_CHECK(strstr(t[0].warn, "Player 2 can't take it: no such file") != NULL);
    for (uint32_t i = 0; i < 3; i++) PURR_CHECK(t[i].count[PURR_SHARE_SWAP] == 0);
    PURR_CHECK(t[2].count[PURR_SHARE_DROP] == 1);

    // The next save tries again, and one of them leaves while it builds
    share_offer(&t[0], 'b');
    share_run(&m, t, 30);
    PURR_CHECK(t[2].build[0] == 'b' && share_ready(&t[2]));
    purr_session_leave(m.session[1]);
    share_run(&m, t, 50);
    PURR_CHECK(t[0].count[PURR_SHARE_SWAP] == 1 && t[2].count[PURR_SHARE_SWAP] == 1);
    PURR_CHECK(t[1].count[PURR_SHARE_SWAP] == 0 && t[1].count[PURR_SHARE_RELEASE] == 1);
    share_close(&m, t);
}
