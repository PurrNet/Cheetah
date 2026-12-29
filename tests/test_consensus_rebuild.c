// Another build of the game put in while a room with no host plays on: sessions of
// one room over a relay of this file's, each as far from it as it likes, each given its new build at another moment.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr/sha256.h"
#include "purr/share.h"
#include "purr_test.h"

#ifndef CONSENSUS_TICKS
#define CONSENSUS_TICKS 1400 // The longest match, which `purr edits`' bench has longer (compiler/cli/tests/edits_bench.c)
#endif
enum { SEATS = 4, TICKS = CONSENSUS_TICKS, FAR = 8 };

// What the room itself needs to be so, wherever it's asked
#define MUST(condition) \
    do { \
        if (!(condition)) { \
            printf("    %s:%d: the test's room: %s\n", __FILE__, __LINE__, #condition); \
            abort(); \
        } \
    } while (0)

// ---- The game, and what a developer makes of it ----

typedef struct first_world {
    uint32_t tick, active, inputs[SEATS + 1], sequence[SEATS];
    uint64_t score, said;
} first_world;

typedef struct wide_state { // The same with a new field, laid out another way
    uint64_t said, score;
    uint32_t added, sequence[SEATS], inputs[SEATS + 1], active, tick, spare;
} wide_state;

static const uint8_t first_id[32] = {1, 9}, same_id[32] = {2, 9}, wide_id[32] = {3, 9}, other_id[32] = {4, 9};

static void first_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt;
    (void)start;
    (void)seed;
    *(first_world *)world = (first_world){0};
}

static void first_run(void *world, uint32_t by)
{
    first_world *w = world;
    for (uint32_t p = 0; p < SEATS; p++) w->score = w->score * 3u + by * (w->inputs[p] + p);
    w->tick++;
}

static void first_tick(void *world, const purr_jobs *jobs) { (void)jobs; first_run(world, 1); }
static void same_tick(void *world, const purr_jobs *jobs) { (void)jobs; first_run(world, 10); }
static void other_tick(void *world, const purr_jobs *jobs) { (void)jobs; first_run(world, 7); }
static void first_copy(void *to, const void *from) { memcpy(to, from, sizeof(first_world)); }
static uint64_t first_hash(const void *world) { return purr_hash(world, sizeof(first_world)); }
static int32_t first_time(const void *world) { return (int32_t)((const first_world *)world)->tick; }
static void first_joined(void *world, purr_player_id p) { ((first_world *)world)->active |= 1u << purr_player_index(p); }

static void first_left(void *world, purr_player_id p)
{
    ((first_world *)world)->active &= ~(1u << purr_player_index(p));
    ((first_world *)world)->inputs[purr_player_index(p)] = 0;
}

static void first_input(void *world, purr_player_id p, const void *input)
{
    ((first_world *)world)->inputs[purr_player_index(p)] = *(const uint8_t *)input;
}

static void first_get(const void *world, uint32_t slot, void *input)
{
    *(uint8_t *)input = (uint8_t)((const first_world *)world)->inputs[slot];
}

static bool first_read(const uint8_t *bytes, uint32_t n, void *input)
{
    if (n != 1u) return false;
    *(uint8_t *)input = *bytes;
    return true;
}

static uint32_t first_write(const void *input, uint8_t *out, uint32_t capacity)
{
    if (!capacity) return 0;
    *out = *(const uint8_t *)input;
    return 1;
}

static bool keep_inputs(void *world, const purr_player_set *keep)
{
    (void)world;
    (void)keep;
    return false;
}

static bool check(const uint8_t *bytes, uint32_t n, uint32_t *channel)
{
    if (channel) *channel = 0;
    return n == 1u && *bytes < 100u;
}

static uint32_t first_sequence(const void *world, purr_player_id p, uint32_t channel)
{
    (void)channel;
    return ((const first_world *)world)->sequence[purr_player_index(p)];
}

static bool first_command(void *world, purr_player_id p, uint32_t channel, uint32_t sequence, const uint8_t *bytes, uint32_t n)
{
    first_world *w = world;
    if (channel || n != 1u || sequence != ++w->sequence[purr_player_index(p)]) return false;
    w->said += *bytes;
    return true;
}

static uint8_t *packed(const void *world, size_t size, uint32_t *out)
{
    uint8_t *bytes = malloc(size);
    MUST(bytes);
    memcpy(bytes, world, size);
    *out = (uint32_t)size;
    return bytes;
}

static uint8_t *first_pack(const void *world, const void *base, const uint8_t *need, uint32_t need_size, bool assets, uint32_t *size)
{
    PURR_CHECK(!base && !need && !need_size && !assets);
    return packed(world, sizeof(first_world), size);
}

static bool first_unpack(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    if (size != sizeof(first_world)) return false;
    memcpy(world, bytes, size);
    return true;
}

static const purr_game first_game = {
    .hash = 1, .simulation = first_id, .pure_start = true, .max_players = SEATS,
    .world_size = sizeof(first_world), .start = first_start, .tick = first_tick, .hash_world = first_hash,
    .copy_world = first_copy, .world_tick = first_time, .player_joined = first_joined, .player_left = first_left,
    .input_size = 1, .max_input_bytes = 1, .set_input = first_input, .read_input = first_read, .write_input = first_write,
    .world_input = first_get, .predict_inputs = keep_inputs, .let_go_inputs = keep_inputs, .check_command = check,
    .command_sequence = first_sequence, .command = first_command, .pack_delta = first_pack, .unpack_delta = first_unpack,
};

static void wide_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt;
    (void)start;
    (void)seed;
    *(wide_state *)world = (wide_state){.added = 5};
}

static void wide_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    wide_state *w = world;
    for (uint32_t p = 0; p < SEATS; p++) w->score = w->score * 5u + w->inputs[p] + p;
    w->added++;
    w->tick++;
}

static void wide_copy(void *to, const void *from) { memcpy(to, from, sizeof(wide_state)); }
static uint64_t wide_hash(const void *world) { return purr_hash(world, sizeof(wide_state)); }
static int32_t wide_time(const void *world) { return (int32_t)((const wide_state *)world)->tick; }
static void wide_joined(void *world, purr_player_id p) { ((wide_state *)world)->active |= 1u << purr_player_index(p); }

static void wide_left(void *world, purr_player_id p)
{
    ((wide_state *)world)->active &= ~(1u << purr_player_index(p));
    ((wide_state *)world)->inputs[purr_player_index(p)] = 0;
}

// Its input is two numbers in one byte... of three, the first of which an old one could be read as
static void wide_input(void *world, purr_player_id p, const void *input)
{
    uint32_t value;
    memcpy(&value, input, sizeof value);
    ((wide_state *)world)->inputs[purr_player_index(p)] = value;
}

static void wide_get(const void *world, uint32_t slot, void *input)
{
    memcpy(input, &((const wide_state *)world)->inputs[slot], sizeof(uint32_t));
}

static bool wide_read(const uint8_t *bytes, uint32_t n, void *input)
{
    if (!n || n > 3u || (n > 1u && !bytes[n - 1u])) return false; // One byte is good here too, and means something else
    uint32_t value = 0;
    for (uint32_t i = 0; i < n; i++) value |= (uint32_t)bytes[i] << 8u * i;
    memcpy(input, &value, sizeof value);
    return true;
}

static uint32_t wide_write(const void *input, uint8_t *out, uint32_t capacity)
{
    uint32_t value;
    memcpy(&value, input, sizeof value);
    const uint32_t n = value >> 16u ? 3u : value >> 8u ? 2u : 1u;
    if (capacity < n) return 0;
    for (uint32_t i = 0; i < n; i++) out[i] = (uint8_t)(value >> 8u * i);
    return n;
}

static uint32_t wide_sequence(const void *world, purr_player_id p, uint32_t channel)
{
    (void)channel;
    return ((const wide_state *)world)->sequence[purr_player_index(p)];
}

static bool wide_command(void *world, purr_player_id p, uint32_t channel, uint32_t sequence, const uint8_t *bytes, uint32_t n)
{
    wide_state *w = world;
    if (channel || n != 1u || sequence != ++w->sequence[purr_player_index(p)]) return false;
    w->said += *bytes;
    return true;
}

static uint8_t *wide_pack(const void *world, const void *base, const uint8_t *need, uint32_t need_size, bool assets, uint32_t *size)
{
    PURR_CHECK(!base && !need && !need_size && !assets);
    return packed(world, sizeof(wide_state), size);
}

static bool wide_unpack(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    if (size != sizeof(wide_state)) return false;
    memcpy(world, bytes, size);
    return true;
}

static const purr_game wide_game = {
    .hash = 2, .simulation = wide_id, .pure_start = true, .max_players = SEATS,
    .world_size = sizeof(wide_state), .start = wide_start, .tick = wide_tick, .hash_world = wide_hash,
    .copy_world = wide_copy, .world_tick = wide_time, .player_joined = wide_joined, .player_left = wide_left,
    .input_size = 4, .max_input_bytes = 3, .set_input = wide_input, .read_input = wide_read, .write_input = wide_write,
    .world_input = wide_get, .predict_inputs = keep_inputs, .let_go_inputs = keep_inputs, .check_command = check,
    .command_sequence = wide_sequence, .command = wide_command, .pack_delta = wide_pack, .unpack_delta = wide_unpack,
};

static purr_game same_game(void)
{
    purr_game g = first_game;
    g.simulation = same_id;
    g.tick = same_tick;
    return g;
}

static purr_game other_game(void)
{
    purr_game g = first_game;
    g.simulation = other_id;
    g.tick = other_tick;
    return g;
}

static bool widen(void *user, const void *from, void *to)
{
    (void)user;
    const first_world *a = from;
    wide_state *b = to;
    *b = (wide_state){.said = a->said, .score = a->score, .added = 5, .active = a->active, .tick = a->tick};
    memcpy(b->sequence, a->sequence, sizeof b->sequence);
    memcpy(b->inputs, a->inputs, sizeof b->inputs);
    return true;
}

// ---- The room ----

typedef struct message {
    uint32_t at, size;
    uint8_t bytes[1200];
} message;

typedef struct peer {
    purr_session *s;
    const purr_game *game, *next;
    uint32_t slot, far; // Steps a message takes, either way
    bool here, live, entering, wide, stubborn;
    uint32_t history;
    bool tool; // It said so in its hello
    message *in;
    uint32_t in_from, in_count, in_room;
    message *out;
    uint32_t out_from, out_count, out_room;
    uint8_t inputs[TICKS][8], sizes[TICKS];
    uint64_t hashes[TICKS];
    bool said[TICKS];
    uint32_t commands, changed_at, notes;
    uint64_t sent;
    char why[256];
} peer;

typedef struct command {
    uint8_t slot, size, bytes[64];
    uint32_t number;
} command;

static struct {
    peer peers[SEATS];
    uint32_t step, tick;
    uint8_t rows[TICKS][512];
    uint32_t sizes[TICKS];
    uint8_t chains[TICKS + 1][32];
    uint32_t active[TICKS + 1], seen[TICKS + 1], received[TICKS + 1][SEATS];
    command commands[256];
    uint32_t command_count;
    uint8_t events[32];
    uint32_t event_size;
    uint32_t whispers, losing; // Tools' messages passed on, and each how many are dropped: 0 for none
} room;

static void queue(message **list, uint32_t *count, uint32_t *space, uint32_t at, const void *bytes, uint32_t size)
{
    MUST(size <= sizeof(*list)->bytes);
    if (*count == *space) {
        *space = *space ? *space * 2u : 64u;
        *list = realloc(*list, *space * sizeof **list);
        MUST(*list);
    }
    message *m = &(*list)[(*count)++];
    m->at = at;
    m->size = size;
    memcpy(m->bytes, bytes, size);
}

static void tell(peer *p, const void *bytes, uint32_t size)
{
    queue(&p->in, &p->in_count, &p->in_room, room.step + p->far, bytes, size);
}

static void peer_send(void *self, purr_address to, const void *data, uint32_t size)
{
    (void)to;
    peer *p = self;
    queue(&p->out, &p->out_count, &p->out_room, room.step + p->far, data, size);
}

static uint32_t peer_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    peer *p = self;
    if (p->in_from == p->in_count || p->in[p->in_from].at > room.step) return 0;
    const message *m = &p->in[p->in_from++];
    MUST(m->size <= capacity);
    memcpy(data, m->bytes, m->size);
    *from = purr_loopback_address(1);
    return m->size;
}

// Each tool hears who has one
static void say_tools(void)
{
    uint8_t said[2] = {0x91, 0};
    for (uint32_t i = 0; i < SEATS; i++) if (room.peers[i].here && room.peers[i].tool) said[1] |= (uint8_t)(1u << i);
    for (uint32_t i = 0; i < SEATS; i++) if (said[1] >> i & 1u) tell(&room.peers[i], said, sizeof said);
}

static void peer_close(void *self)
{
    peer *p = self;
    const bool tool = p->here && p->tool;
    if (p->live) {
        room.events[room.event_size++] = 1;
        room.events[room.event_size++] = (uint8_t)p->slot;
    }
    p->live = p->entering = p->here = false;
    if (tool) say_tools();
}

static void (*script)(const peer *p, uint32_t tick, void *input); // What a test has everyone do, instead
static uint32_t lost_from, lost_to; // The first seat's inputs of these ticks come too late

static void sample(void *user, uint32_t tick, void *input)
{
    peer *p = user;
    if (script) {
        script(p, tick, input);
        return;
    }
    const uint32_t value = 1u + (tick / 5u + p->slot * 3u) % 9u;
    const uint32_t wide = value | value << 8u;
    if (p->wide) memcpy(input, &wide, sizeof wide);
    else *(uint8_t *)input = (uint8_t)value;
}

static void u32(purr_writer *w, uint32_t v) { purr_write_u32(w, v); }

// A seat of the room taken: at its first tick, or later from the last 300th's world, given with its hash
static void enter(uint32_t slot, const purr_game *game, uint32_t far, uint32_t boundary, uint64_t hash, const void *world, uint32_t size)
{
    peer *p = &room.peers[slot];
    *p = (peer){.slot = slot, .game = game, .far = far, .here = true, .wide = game->hash == 2u};
    p->s = purr_session_create(&(purr_session_desc){.game = game, .sample = sample, .user = p});
    purr_session_join_consensus(p->s, (purr_transport){.self = p, .send = peer_send, .receive = peer_receive, .close = peer_close},
                                purr_loopback_address(1), NULL, 0);
    uint8_t bytes[512];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_bytes(&w, (const uint8_t[]){0x80, 3, SEATS, (uint8_t)slot}, 4);
    u32(&w, 87);
    u32(&w, 216000);
    u32(&w, 60);
    u32(&w, room.tick);
    purr_write_bytes(&w, room.chains[room.tick], 32);
    u32(&w, boundary);
    if (boundary) {
        uint8_t digest[32];
        purr_sha256_of(world, size, digest);
        purr_write_bytes(&w, room.chains[boundary], 32);
        purr_write_u64(&w, hash);
        purr_write_u8(&w, (uint8_t)room.active[boundary]);
        purr_write_u8(&w, (uint8_t)room.seen[boundary]);
        purr_write_u8(&w, 3); // The first two agree on it, and the first gives it
        purr_write_u8(&w, 0);
        for (uint32_t i = 0; i < SEATS; i++) u32(&w, room.received[boundary][i]);
        u32(&w, size);
        purr_write_bytes(&w, digest, 32);
    }
    MUST(!w.overflow);
    p->history = room.tick;
    tell(p, bytes, w.size);
    if (boundary) {
        w.size = 0;
        purr_write_u8(&w, 0x86);
        u32(&w, boundary);
        u32(&w, 0);
        purr_write_bytes(&w, world, size);
        MUST(!w.overflow && size <= 1024u);
        tell(p, bytes, w.size);
    }
    p->entering = !room.tick;
}

static void give_rows(peer *p, uint32_t from, uint32_t to)
{
    for (uint32_t t = from; t < to; t++) {
        uint8_t bytes[600];
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        purr_write_u8(&w, 0x81);
        purr_write_u8(&w, 0); // No report
        purr_write_u64(&w, 0);
        purr_write_bytes(&w, room.rows[t], room.sizes[t]);
        tell(p, bytes, w.size);
    }
}

static void hear(peer *p, const uint8_t *m, uint32_t size)
{
    purr_reader r = {m, size, 1, false};
    const uint32_t number = size >= 5u ? purr_read_u32(&r) : 0;
    if (m[0] == 0x10) {
        MUST(number < TICKS && size > 5u && size <= 13u);
        if (number < room.tick || (!p->slot && number >= lost_from && number < lost_to)) return; // Too late
        memcpy(p->inputs[number], m + 5, size - 5u);
        p->sizes[number] = (uint8_t)(size - 5u);
    } else if (m[0] == 0x11) {
        MUST(room.command_count < 256u && size > 5u && size <= 69u);
        command *c = &room.commands[room.command_count++];
        *c = (command){.slot = (uint8_t)p->slot, .size = (uint8_t)(size - 5u), .number = number};
        memcpy(c->bytes, m + 5, size - 5u);
    } else if (m[0] == 0x13) {
        MUST(number < TICKS && !p->said[number]);
        p->hashes[number] = purr_read_u64(&r);
        p->said[number] = true;
    } else if (m[0] == 0x15) {
        if (number < p->history) {
            give_rows(p, number, number + 128u < p->history ? number + 128u : p->history);
            return;
        }
        uint8_t bytes[38];
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        const bool last = room.tick - number <= 128u;
        purr_write_u8(&w, 0x87);
        u32(&w, room.tick);
        purr_write_bytes(&w, room.chains[room.tick], 32);
        purr_write_u8(&w, last ? 1 : 0);
        tell(p, bytes, w.size);
        p->history = room.tick;
        give_rows(p, number, last || number + 128u > room.tick ? room.tick : number + 128u);
        p->entering = last;
    } else if (m[0] == 0x03) {
        PURR_CHECK(size == 33u && !memcmp(m + 1, purr_game_simulation(p->game), 32));
        p->notes++;
    } else if (m[0] == 0x1b) {
        MUST(size > 2u && size <= 1199u && m[1] < SEATS && m[1] != p->slot && p->tool);
        if (!room.peers[m[1]].here || !room.peers[m[1]].tool || (room.losing && ++room.whispers % room.losing == 0)) return;
        uint8_t bytes[1199];
        memcpy(bytes, m, size);
        bytes[0] = 0x90;
        bytes[1] = (uint8_t)p->slot;
        tell(&room.peers[m[1]], bytes, size);
    }
}

static void close_tick(void)
{
    MUST(room.tick < TICKS);
    uint32_t active = room.active[room.tick], seen = room.seen[room.tick];
    for (uint32_t i = 0; i < SEATS; i++) {
        if (!room.peers[i].entering) continue;
        room.peers[i].entering = false;
        room.peers[i].live = true;
        room.events[room.event_size++] = 0;
        room.events[room.event_size++] = (uint8_t)i;
    }
    purr_writer w = {room.rows[room.tick], sizeof room.rows[0], 0, false, false};
    purr_write_varint(&w, room.tick);
    purr_write_u8(&w, (uint8_t)(room.event_size / 2u));
    purr_write_bytes(&w, room.events, room.event_size);
    for (uint32_t i = 0; i < room.event_size; i += 2u) active ^= 1u << room.events[i + 1u];
    seen |= active;
    room.event_size = 0;
    uint8_t late = 0;
    for (uint32_t i = 0; i < SEATS; i++) if ((active >> i & 1u) && !room.peers[i].sizes[room.tick]) late |= (uint8_t)(1u << i);
    purr_write_u8(&w, late);
    for (uint32_t i = 0; i < SEATS; i++) {
        const peer *p = &room.peers[i];
        if (!(active >> i & 1u) || (late >> i & 1u)) continue;
        purr_write_u8(&w, p->sizes[room.tick]);
        purr_write_bytes(&w, p->inputs[room.tick], p->sizes[room.tick]);
    }
    memcpy(room.received[room.tick + 1u], room.received[room.tick], sizeof room.received[0]);
    const uint32_t at = w.size;
    uint32_t count = 0, kept = 0;
    purr_write_u8(&w, 0);
    for (uint32_t i = 0; i < room.command_count; i++) {
        const command *c = &room.commands[i];
        if (!(active >> c->slot & 1u)) continue;
        if (count == 8u) {
            room.commands[kept++] = *c;
            continue;
        }
        purr_write_u8(&w, c->slot);
        purr_write_varint(&w, c->number);
        purr_write_u8(&w, c->size);
        purr_write_bytes(&w, c->bytes, c->size);
        MUST(c->number == ++room.received[room.tick + 1u][c->slot]);
        count++;
    }
    room.command_count = kept;
    MUST(!w.overflow);
    room.rows[room.tick][at] = (uint8_t)count;
    room.sizes[room.tick] = w.size;
    uint8_t joined[32 + 512];
    memcpy(joined, room.chains[room.tick], 32);
    memcpy(joined + 32, room.rows[room.tick], w.size);
    purr_sha256_of(joined, 32u + w.size, room.chains[room.tick + 1u]);
    uint8_t row[513] = {0x82};
    memcpy(row + 1, room.rows[room.tick], w.size);
    for (uint32_t i = 0; i < SEATS; i++) if (room.peers[i].live) tell(&room.peers[i], row, w.size + 1u);
    room.tick++;
    room.active[room.tick] = active;
    room.seen[room.tick] = seen;
}

static bool connected(const peer *p)
{
    return p->s && purr_session_status_of(p->s).client.state == PURR_SESSION_CONNECTED;
}

// A sixtieth of a second for everyone: what a host does each frame, then its session's update
static void step_room(void)
{
    room.step++;
    for (uint32_t i = 0; i < SEATS; i++) {
        peer *p = &room.peers[i];
        while (p->here && p->out_from < p->out_count && p->out[p->out_from].at <= room.step) {
            const message m = p->out[p->out_from++];
            hear(p, m.bytes, m.size);
        }
    }
    if (room.step > 9u) close_tick();
    for (uint32_t i = 0; i < SEATS; i++) {
        peer *p = &room.peers[i];
        if (!p->s) continue;
        if (p->next && !p->stubborn && purr_session_rebuild(p->s, p->next)) {
            const bool another = memcmp(purr_game_simulation(p->game), purr_game_simulation(p->next), 32) != 0;
            if (another) p->changed_at = purr_session_status_of(p->s).client.verified_tick;
            if (p->next->hash != p->game->hash) MUST(purr_session_migrate(p->s, p->next, widen, NULL));
            else purr_session_set_game(p->s, p->next);
            p->game = p->next;
            p->wide = p->game->hash == 2u;
            p->next = NULL;
            PURR_CHECK(purr_session_game(p->s) == p->game);
        }
        purr_session_update(p->s, room.step / 60.0);
        purr_session_event event;
        while (purr_session_next_event(p->s, &event))
            if (event.kind == PURR_SESSION_DISCONNECTED_EVENT) strncpy(p->why, event.message, sizeof p->why - 1u);
        if (connected(p) && room.step % 7u == i && room.tick + 60u < TICKS) {
            const uint8_t by = (uint8_t)(1u + room.step % 50u);
            if (purr_session_send_command(p->s, &by, 1)) {
                p->commands++;
                p->sent += by;
            }
        }
    }
}

static void steps(uint32_t n)
{
    while (n--) step_room();
}

static void open_room(uint32_t players)
{
    memset(&room, 0, sizeof room);
    static const uint32_t far[SEATS] = {1, 3, FAR, 2};
    for (uint32_t i = 0; i < players; i++) enter(i, &first_game, far[i], 0, 0, NULL, 0);
}

static void close_all(void)
{
    for (uint32_t i = 0; i < SEATS; i++) {
        purr_session_destroy(room.peers[i].s);
        free(room.peers[i].in);
        free(room.peers[i].out);
    }
}

// Everyone who said a tick's hash said the same one. How many ticks two or more said.
static uint32_t agreed(void)
{
    uint32_t both = 0;
    for (uint32_t t = 0; t < room.tick; t++) {
        const peer *first = NULL;
        uint32_t with = 0;
        for (uint32_t i = 0; i < SEATS; i++) {
            const peer *p = &room.peers[i];
            if (!p->said[t]) continue;
            if (!first) first = p;
            if (p->hashes[t] != first->hashes[t]) {
                PURR_CHECK(p->hashes[t] == first->hashes[t]);
                printf("    tick %u: player %u and player %u disagree\n", (unsigned)t, (unsigned)first->slot, (unsigned)i);
                return 0;
            }
            with++;
        }
        both += with > 1u;
    }
    return both;
}

static const void *verified(uint32_t slot)
{
    const purr_view_worlds view = purr_session_view(room.peers[slot].s);
    MUST(view.verified);
    return view.verified;
}

// ---- The tests ----

PURR_TEST(consensus_rebuild_alone_in_a_room_goes_in_at_once_and_the_match_goes_on)
{
    const purr_game same = same_game();
    open_room(1);
    steps(100);
    room.peers[0].next = &same;
    steps(8);
    PURR_CHECK(room.peers[0].game == &same && room.peers[0].changed_at > 80u && room.peers[0].notes <= 1u);
    steps(60);
    PURR_CHECK(connected(&room.peers[0]) && room.peers[0].notes == 1u);
    PURR_CHECK(((const first_world *)verified(0))->tick > 150u);
    close_all();
}

static void change(const purr_game *next, uint32_t before)
{
    open_room(3);
    steps(before);
    // Each has it at another moment: nothing changes till the last does
    room.peers[1].next = next;
    steps(25);
    room.peers[0].next = next;
    steps(25);
    PURR_CHECK(room.peers[0].game == &first_game && room.peers[1].game == &first_game);
    purr_rebuild_wait wait = purr_session_rebuild_wait_of(room.peers[0].s);
    PURR_CHECK(wait.without == 4u && !wait.with);
    wait = purr_session_rebuild_wait_of(room.peers[2].s);
    PURR_CHECK(!wait.without && wait.with == 3u);
    room.peers[2].next = next;
    steps(120);
    for (uint32_t i = 0; i < 3; i++) {
        PURR_CHECK(connected(&room.peers[i]) && room.peers[i].game == next && room.peers[i].notes == 1u);
        PURR_CHECK(room.peers[i].changed_at && room.peers[i].changed_at == room.peers[0].changed_at);
    }
    steps(400);
    PURR_CHECK(agreed() > before + 500u);
}

PURR_TEST(consensus_rebuild_takes_new_code_in_at_one_tick_on_every_machine)
{
    const purr_game same = same_game();
    static const uint32_t before[] = {100, 210, 235, 262, 300}; // Around a checkpoint, which has everyone say it again
    for (uint32_t i = 0; i < 5; i++) {
        change(&same, before[i]);
        steps(60); // No more is sent meanwhile? It is: count what everyone's last world has
        const first_world *w = verified(0);
        for (uint32_t p = 0; p < 3; p++) {
            // Not one lost or taken twice, those on their way at the change too: what's missing is still on its way
            const uint32_t missing = room.peers[p].commands - w->sequence[p];
            PURR_CHECK(w->sequence[p] <= room.peers[p].commands && missing <= 4u);
            PURR_CHECK(w->inputs[p] >= 1u && w->inputs[p] <= 9u);
        }
        close_all();
    }
}

// A game whose Sanitize makes another input of its own result
static void doubled_input(void *world, purr_player_id p, const void *input)
{
    ((first_world *)world)->inputs[purr_player_index(p)] = *(const uint8_t *)input * 2u;
}

static void doubled_script(const peer *p, uint32_t tick, void *input)
{
    (void)tick;
    *(uint8_t *)input = !p->slot && p->game->simulation == same_id ? 2 : 1;
}

PURR_TEST(consensus_rebuild_gives_the_new_code_the_inputs_sanitize_changes_again)
{
    purr_game before = first_game, after = same_game();
    before.set_input = after.set_input = doubled_input;
    memset(&room, 0, sizeof room);
    script = doubled_script;
    for (uint32_t i = 0; i < 2; i++) enter(i, &before, 1, 0, 0, NULL, 0);
    steps(100);
    room.peers[0].next = room.peers[1].next = &after;
    steps(100);
    PURR_CHECK(room.peers[0].game == &after && room.peers[1].game == &after);
    PURR_CHECK(((const first_world *)verified(0))->inputs[0] == 4u && ((const first_world *)verified(1))->inputs[0] == 4u);
    PURR_CHECK(agreed() > 150u);
    script = NULL;
    close_all();
}

// ---- Inputs a game's Sanitize changes, for one who joins from a checkpoint and those who were there ----

typedef struct clean_input {
    uint8_t gear, boost, turn, extra; // `turn` is movement: one tick's (purr_game.spend_input)
} clean_input;

static void (*sanitize)(clean_input *in);

// (As a generated game's: false where the world that has it isn't the one it would make now)
static bool clean_spend(void *input)
{
    clean_input *in = input;
    const bool moved = in->turn != 0;
    in->turn = 0;
    clean_input again = *in;
    sanitize(&again);
    return !moved && !again.turn;
}

static void clean_set(void *world, purr_player_id p, const void *input)
{
    first_world *w = world;
    clean_input in = *(const clean_input *)input;
    sanitize(&in);
    memcpy(&w->inputs[purr_player_index(p)], &in, sizeof in);
    w->active |= 0x100u << purr_player_index(p); // Given for this tick
}

static void clean_get(const void *world, uint32_t slot, void *input)
{
    memcpy(input, &((const first_world *)world)->inputs[slot], sizeof(clean_input));
}

static void clean_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    first_world *w = world;
    for (uint32_t p = 0; p < SEATS; p++) {
        clean_input in;
        memcpy(&in, &w->inputs[p], sizeof in);
        if (!(w->active >> (8u + p) & 1u)) in.turn = 0;
        memcpy(&w->inputs[p], &in, sizeof in);
    }
    w->active &= 0xffu;
    first_run(w, 1);
}

static bool clean_read(const uint8_t *bytes, uint32_t n, void *input)
{
    if (n != sizeof(clean_input)) return false;
    memcpy(input, bytes, n);
    return true;
}

static uint32_t clean_write(const void *input, uint8_t *out, uint32_t capacity)
{
    if (capacity < sizeof(clean_input)) return 0;
    memcpy(out, input, sizeof(clean_input));
    return sizeof(clean_input);
}

static uint32_t clean_write_delta(const void *input, const void *previous, uint8_t *out, uint32_t capacity)
{
    const uint8_t *in = input, *from = previous;
    uint32_t n = 1;
    if (!capacity) return 0;
    out[0] = 0;
    for (uint32_t i = 0; i < sizeof(clean_input); i++) {
        if (in[i] == from[i]) continue;
        if (n == capacity) return 0;
        out[0] |= (uint8_t)(1u << i);
        out[n++] = in[i];
    }
    return n;
}

static bool clean_read_delta(const uint8_t *bytes, uint32_t size, const void *previous, void *input)
{
    uint8_t *to = input;
    uint32_t n = 1;
    if (!size) return false;
    memcpy(to, previous, sizeof(clean_input));
    for (uint32_t i = 0; i < sizeof(clean_input); i++) {
        if (!(bytes[0] >> i & 1u)) continue;
        if (n == size) return false;
        to[i] = bytes[n++];
    }
    return n == size;
}

static void clean_owe(const void *missed, void *input)
{
    ((clean_input *)input)->turn = (uint8_t)(((clean_input *)input)->turn + ((const clean_input *)missed)->turn);
}

static void no_boost_in_a_turn(clean_input *in) { if (in->turn) in->boost = 0; }
static void no_boost_in_neutral(clean_input *in) { if (!in->gear) in->boost = 0; }
static void turns_in_gear(clean_input *in) { if (in->gear) in->turn = 1; }
static void doubles(clean_input *in) { in->extra = (uint8_t)(in->extra * 2u); }

static void turn_script(const peer *p, uint32_t tick, void *input)
{
    *(clean_input *)input = p->slot ? (clean_input){.gear = 1} : (clean_input){.boost = 1, .turn = tick < 299u};
}

static void neutral_script(const peer *p, uint32_t tick, void *input)
{
    *(clean_input *)input = p->slot ? (clean_input){.gear = 1} : (clean_input){.gear = tick >= 304u, .boost = 1, .extra = 123};
}

static void gear_script(const peer *p, uint32_t tick, void *input)
{
    (void)tick;
    *(clean_input *)input = (clean_input){.gear = !p->slot};
}

static void double_script(const peer *p, uint32_t tick, void *input)
{
    *(clean_input *)input = (clean_input){.extra = !p->slot && tick >= 300u ? 2 : 1};
}

PURR_TEST(consensus_sanitized_inputs_are_the_same_for_one_who_joins_from_a_checkpoint)
{
    static const struct {
        const char *what;
        void (*sanitize)(clean_input *in);
        void (*script)(const peer *p, uint32_t tick, void *input);
        uint32_t lost_from, lost_to;
    } cases[] = {
        {"changed by the movement, then a late tick", no_boost_in_a_turn, turn_script, 299, 300},
        {"late from the checkpoint on, then a difference", no_boost_in_neutral, neutral_script, 300, 304},
        {"movement of Sanitize's own", turns_in_gear, gear_script, 0, 0},
        {"another each time", doubles, double_script, 0, 0},
    };
    purr_game game = first_game;
    game.tick = clean_tick;
    game.input_size = game.max_input_bytes = sizeof(clean_input);
    game.set_input = clean_set;
    game.world_input = clean_get;
    game.read_input = clean_read;
    game.write_input = clean_write;
    game.read_input_delta = clean_read_delta;
    game.write_input_delta = clean_write_delta;
    game.spend_input = clean_spend;
    game.owe_input = clean_owe;
    for (uint32_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        printf("    %s\n", cases[i].what);
        sanitize = cases[i].sanitize;
        script = cases[i].script;
        lost_from = cases[i].lost_from;
        lost_to = cases[i].lost_to;
        memset(&room, 0, sizeof room);
        for (uint32_t p = 0; p < 2; p++) enter(p, &game, 1, 0, 0, NULL, 0);
        first_world world = {0};
        while (room.tick < 400u) {
            step_room();
            const purr_view_worlds view = purr_session_view(room.peers[0].s);
            if (view.verified && view.verified_tick == 300u) memcpy(&world, view.verified, sizeof world);
        }
        MUST(world.tick == 300u && room.peers[0].said[299]);
        enter(2, &game, 2, 300, room.peers[0].hashes[299], &world, sizeof world);
        steps(200);
        uint32_t said = 0;
        for (uint32_t t = 0; t < room.tick; t++) said += room.peers[2].said[t];
        PURR_CHECK(connected(&room.peers[2]) && said > 100u && agreed() > 500u);
        close_all();
    }
    script = NULL;
    lost_from = lost_to = 0;
}

PURR_TEST(consensus_rebuild_takes_another_data_layout_in_and_its_inputs_count_again)
{
    change(&wide_game, 120);
    const wide_state *w = verified(0);
    PURR_CHECK(w->added == 5u + w->tick - room.peers[0].changed_at);
    for (uint32_t p = 0; p < 3; p++) PURR_CHECK(w->inputs[p] >= 0x101u && w->sequence[p] > 40u);
    close_all();
}

PURR_TEST(consensus_rebuild_waits_for_a_player_without_it_and_goes_in_as_they_leave)
{
    const purr_game same = same_game();
    open_room(3);
    steps(60);
    room.peers[0].next = room.peers[1].next = &same;
    steps(500); // Past a checkpoint, and the match plays on for everyone
    PURR_CHECK(room.peers[0].game == &first_game && connected(&room.peers[0]) && connected(&room.peers[2]));
    PURR_CHECK(purr_session_rebuild_wait_of(room.peers[0].s).without == 4u);
    purr_session_leave(room.peers[2].s);
    steps(90);
    PURR_CHECK(room.peers[0].game == &same && room.peers[1].game == &same);
    PURR_CHECK(room.peers[0].changed_at == room.peers[1].changed_at);
    steps(100);
    PURR_CHECK(agreed() > 600u);
    close_all();
}

PURR_TEST(consensus_rebuild_taken_back_never_goes_in_and_a_newer_one_does)
{
    const purr_game same = same_game(), other = other_game();
    open_room(3);
    steps(60);
    room.peers[0].next = room.peers[1].next = &same;
    steps(30);
    peer *p = &room.peers[0];
    p->next = NULL; // Its developer saved again, before the third had the first
    PURR_CHECK(!purr_session_rebuild_take_back(p->s));
    uint32_t took = 0;
    while (!purr_session_rebuild_take_back(p->s) && took++ < 20u) step_room();
    PURR_CHECK(took && took < 20u);
    room.peers[2].next = &same;
    steps(60);
    PURR_CHECK(room.peers[1].game == &first_game && room.peers[2].game == &first_game);
    room.peers[0].next = room.peers[1].next = room.peers[2].next = &other;
    steps(120);
    for (uint32_t i = 0; i < 3; i++) PURR_CHECK(connected(&room.peers[i]) && room.peers[i].game == &other);
    // ...and back to the first code, as an edit undone is
    room.peers[0].next = room.peers[1].next = room.peers[2].next = &first_game;
    steps(300);
    for (uint32_t i = 0; i < 3; i++) PURR_CHECK(connected(&room.peers[i]) && room.peers[i].game == &first_game && room.peers[i].notes == 2u);
    PURR_CHECK(agreed() > 500u);
    close_all();
}

// One that differs in nothing the room runs (what a machine shows) asks nobody
PURR_TEST(consensus_rebuild_of_the_same_simulation_asks_nobody)
{
    purr_game views = first_game;
    open_room(3);
    steps(100);
    room.peers[1].next = &views;
    steps(1);
    PURR_CHECK(room.peers[1].game == &views && !room.peers[1].changed_at);
    steps(200);
    PURR_CHECK(room.peers[0].game == &first_game && connected(&room.peers[1]) && !room.peers[1].notes);
    PURR_CHECK(agreed() > 250u);
    close_all();
}

PURR_TEST(consensus_rebuild_everyone_agreed_on_ends_the_match_of_a_machine_that_cannot_put_it_in)
{
    const purr_game same = same_game();
    open_room(2);
    steps(60);
    room.peers[0].next = room.peers[1].next = &same;
    steps(1);
    room.peers[1].stubborn = true;
    steps(500);
    PURR_CHECK(connected(&room.peers[0]) && room.peers[0].game == &same);
    steps(200);
    PURR_CHECK(!connected(&room.peers[1]) && strstr(room.peers[1].why, "couldn't take the change in"));
    PURR_CHECK(connected(&room.peers[0]));
    close_all();
}

// Whoever joins after it has the build the room runs, from a world of after the change. With the one it was opened with
// they're told, whether they read past the change or are given such a world; and nobody runs a record past it.
PURR_TEST(consensus_rebuild_lets_in_who_has_the_running_build_and_tells_who_has_not)
{
    const purr_game same = same_game();
    for (uint32_t way = 0; way < 5; way++) {
        const bool wide = way == 1;
        const purr_game *next = wide ? &wide_game : &same;
        open_room(2);
        steps(100);
        room.peers[0].next = room.peers[1].next = next;
        first_world world;
        wide_state state;
        uint64_t hash = 0;
        while (room.tick < 400u) {
            step_room();
            const purr_view_worlds view = purr_session_view(room.peers[0].s);
            if (!view.verified || view.verified_tick != 300u) continue;
            hash = room.peers[0].hashes[299];
            if (wide) memcpy(&state, view.verified, sizeof state);
            else memcpy(&world, view.verified, sizeof world);
        }
        MUST(room.peers[0].game == next && room.peers[0].said[299]);
        hash = room.peers[0].hashes[299];
        if (way < 2) {
            enter(2, next, 2, 300, hash, wide ? (const void *)&state : &world, wide ? sizeof state : sizeof world);
        } else if (way == 2) {
            enter(2, &first_game, 2, 0, 0, NULL, 0); // From the first tick on
        } else if (way == 3) {
            enter(2, &first_game, 2, 300, hash, &world, sizeof world);
        } else {
            enter(2, next, 2, 0, 0, NULL, 0); // The build that runs, but not from before the change: those ticks weren't its
        }
        steps(200);
        if (way < 2) {
            PURR_CHECK(connected(&room.peers[2]));
            uint32_t said = 0;
            for (uint32_t t = 0; t < room.tick; t++) said += room.peers[2].said[t];
            PURR_CHECK(said > 100u && agreed() > 450u);
            // ...and the next change waits for them as for anyone
            const purr_game other = other_game();
            if (!wide) {
                room.peers[0].next = room.peers[1].next = room.peers[2].next = &other;
                steps(150);
                PURR_CHECK(room.peers[2].game == &other && room.peers[0].game == &other && agreed() > 550u);
            }
        } else {
            PURR_CHECK(!connected(&room.peers[2])
                && strstr(room.peers[2].why, way == 4 ? "Join again in a few seconds" : "changed the game's code after they opened it"));
            PURR_CHECK(connected(&room.peers[0]) && agreed() > 400u);
        }
        close_all();
    }
}

PURR_TEST(consensus_rebuild_ends_what_a_record_can_be_verified_to)
{
    const purr_game same = same_game();
    open_room(2);
    steps(60);
    room.peers[0].next = room.peers[1].next = &same;
    steps(60);
    MUST(room.peers[0].changed_at);
    static uint8_t bytes[TICKS * 64];
    uint32_t size = 0;
    for (uint32_t t = 0; t < room.tick; t++) {
        MUST(size + room.sizes[t] <= sizeof bytes);
        memcpy(bytes + size, room.rows[t], room.sizes[t]);
        size += room.sizes[t];
    }
    uint8_t digest[32];
    purr_sha256_of(bytes, size, digest);
    const purr_consensus_record record = {.simulation = first_id, .digest = digest, .data = bytes, .size = size, .players = SEATS,
                                          .seed = 87, .ticks = room.tick};
    static uint64_t hashes[TICKS];
    uint32_t applied = 9;
    first_world world = {0};
    PURR_CHECK(!purr_consensus_verify(&first_game, &record, &world, hashes, &applied) && !applied);
    // A tick at a time, it is every tick of before the change, and says that is why it ends
    memset(&world, 0, sizeof world);
    purr_consensus_playback play;
    MUST(purr_consensus_playback_open(&play, &first_game, &record, &world));
    uint32_t ran = 0;
    while (purr_consensus_playback_next(&play, hashes) > 0) {
        PURR_CHECK(!room.peers[0].said[ran] || hashes[0] == room.peers[0].hashes[ran]);
        ran++;
    }
    purr_consensus_playback_close(&play);
    PURR_CHECK(play.changed && !play.finished && ran == room.peers[0].changed_at);
    // One that ends before a change, or whose bytes are cut, is not said to have one
    uint32_t cut = 0;
    for (uint32_t t = 0; t < 30u; t++) cut += room.sizes[t];
    for (uint32_t broken = 0; broken < 2; broken++) {
        purr_sha256_of(bytes, cut - broken, digest);
        const purr_consensus_record part = {.simulation = first_id, .digest = digest, .data = bytes, .size = cut - broken,
                                            .players = SEATS, .seed = 87, .ticks = 30};
        memset(&world, 0, sizeof world);
        MUST(purr_consensus_playback_open(&play, &first_game, &part, &world));
        int step;
        while ((step = purr_consensus_playback_next(&play, hashes)) > 0) {}
        purr_consensus_playback_close(&play);
        PURR_CHECK(!play.changed && step == (broken ? -1 : 0));
    }
    close_all();
}

// ---- Edits sent from one machine's tool to the others' (purr/share.h) ----

typedef struct tool {
    purr_share *x;
    uint32_t count[PURR_SHARE_RUNS + 1u];
    char runs[PURR_SHARE_IDENTITY + 1u], build[PURR_SHARE_IDENTITY + 1u], note[512], warn[512];
    uint32_t build_size, takes; // Steps it takes to build one: 0 for never
    uint32_t built_at;
} tool;

static tool tools[SEATS];
static purr_game builds[3]; // What the tools can build: the first, and two edits of it

static void name_of(const purr_game *g, char out[PURR_SHARE_IDENTITY + 1u])
{
    for (uint32_t i = 0; i < 32u; i++) snprintf(out + i * 2u, 3, "%02x", purr_game_simulation(g)[i]);
}

static const purr_game *build_named(const char *name)
{
    for (uint32_t i = 0; i < 3u; i++) {
        char of[PURR_SHARE_IDENTITY + 1u];
        name_of(&builds[i], of);
        if (!memcmp(of, name, PURR_SHARE_IDENTITY)) return &builds[i];
    }
    return NULL;
}

static void step_tools(uint32_t n)
{
    while (n--) {
        step_room();
        for (uint32_t i = 0; i < SEATS; i++) {
            tool *t = &tools[i];
            peer *p = &room.peers[i];
            if (!t->x || !p->s) continue;
            purr_share_update(t->x, p->s, room.step / 60.0);
            if (t->built_at && room.step >= t->built_at) {
                t->built_at = 0;
                PURR_CHECK(purr_share_say(t->x, PURR_SHARE_READY, (const uint8_t *)t->build, PURR_SHARE_IDENTITY));
            }
            const uint8_t *bytes;
            uint32_t size;
            purr_share_event event;
            while ((event = purr_share_next(t->x, &bytes, &size)) != 0) {
                t->count[event]++;
                char *line = event == PURR_SHARE_NOTE ? t->note : event == PURR_SHARE_WARN ? t->warn : NULL;
                if (line) snprintf(line, sizeof t->note, "%.*s", (int)size, (const char *)bytes);
                if (event == PURR_SHARE_HOLD || event == PURR_SHARE_RUNS) memcpy(t->runs, bytes, PURR_SHARE_IDENTITY);
                if (event == PURR_SHARE_DROP) t->built_at = 0, p->next = NULL;
                if (event == PURR_SHARE_SWAP) p->next = build_named((const char *)bytes);
                if (event != PURR_SHARE_BUILD) continue;
                memcpy(t->build, bytes, PURR_SHARE_IDENTITY);
                t->build_size = size - PURR_SHARE_IDENTITY;
                if (t->takes) t->built_at = room.step + t->takes;
            }
        }
    }
}

static void open_tools(uint32_t players)
{
    builds[0] = first_game;
    builds[1] = same_game();
    builds[2] = other_game();
    memset(tools, 0, sizeof tools);
    open_room(players);
    for (uint32_t i = 0; i < players; i++) {
        static const char *const machines[SEATS] = {"one", "two", "three", "four"};
        room.peers[i].tool = true;
        tools[i].x = purr_share_create(machines[i], PURR_SHARE_YES);
        tools[i].takes = 20u + i * 7u;
    }
    say_tools();
}

static void close_tools(void)
{
    close_all();
    for (uint32_t i = 0; i < SEATS; i++) purr_share_free(tools[i].x);
}

// Player `i` saved build `which`, a change of the one that runs, with `size` bytes for the others
static bool save(uint32_t i, uint32_t which, uint32_t size)
{
    static uint8_t edit[2u * PURR_SHARE_IDENTITY + 60000u];
    char name[PURR_SHARE_IDENTITY + 1u];
    name_of(&builds[which], name);
    memcpy(edit, name, PURR_SHARE_IDENTITY);
    memcpy(edit + PURR_SHARE_IDENTITY, tools[i].runs, PURR_SHARE_IDENTITY);
    return purr_share_say(tools[i].x, PURR_SHARE_OFFER, edit, 2u * PURR_SHARE_IDENTITY + size);
}

static bool all_run(uint32_t players, uint32_t which)
{
    for (uint32_t i = 0; i < players; i++) {
        if (!connected(&room.peers[i]) || purr_game_simulation(room.peers[i].game) != purr_game_simulation(&builds[which])) return false;
        if (room.peers[i].changed_at != room.peers[0].changed_at) return false;
    }
    return true;
}

PURR_TEST(consensus_edits_go_to_every_machine_whoever_saved)
{
    open_tools(3);
    room.losing = 5;
    step_tools(60);
    for (uint32_t i = 0; i < 3; i++) PURR_CHECK(tools[i].count[PURR_SHARE_HOLD] == 1);
    PURR_CHECK(save(1, 1, 60000));
    step_tools(20);
    PURR_CHECK(room.peers[1].game == &first_game);
    step_tools(240);
    PURR_CHECK(all_run(3, 1));
    for (uint32_t i = 0; i < 3; i++) PURR_CHECK(tools[i].count[PURR_SHARE_RUNS] == 1 && !tools[i].count[PURR_SHARE_WARN]);
    PURR_CHECK(tools[0].build_size == 60000u && tools[2].build_size == 60000u && !tools[1].count[PURR_SHARE_BUILD]);
    PURR_CHECK(strcmp(tools[0].note, "building Player 2's edit") == 0);
    // Another's, of what runs now. One of what ran before is no change of it.
    memcpy(tools[2].build, tools[2].runs, PURR_SHARE_IDENTITY);
    name_of(&builds[0], tools[2].runs);
    PURR_CHECK(!save(2, 2, 100));
    memcpy(tools[2].runs, tools[2].build, PURR_SHARE_IDENTITY);
    PURR_CHECK(save(2, 2, 100));
    step_tools(300);
    PURR_CHECK(all_run(3, 2) && agreed() > 500u);
    close_tools();
}

// The last save counts, on every machine: the other's tool hears what runs, to make its own again of that
PURR_TEST(consensus_edits_of_two_at_once_leave_one)
{
    for (uint32_t apart = 0; apart < 12; apart += 3) {
        open_tools(3);
        step_tools(60);
        PURR_CHECK(save(0, 1, 100));
        step_tools(apart);
        PURR_CHECK(save(2, 2, 100));
        step_tools(300);
        const uint32_t now = room.peers[0].game == &builds[1] ? 1u : 2u;
        PURR_CHECK(all_run(3, now));
        for (uint32_t i = 0; i < 3; i++) PURR_CHECK(tools[i].count[PURR_SHARE_RUNS] == 1 && !tools[i].count[PURR_SHARE_WARN]);
        PURR_CHECK(save(now == 1u ? 2 : 0, now == 1u ? 2 : 1, 100));
        step_tools(300);
        PURR_CHECK(all_run(3, 3u - now) && agreed() > 500u);
        close_tools();
    }
}

PURR_TEST(consensus_edits_ask_each_person_once_and_wait_for_who_cannot_take_them)
{
    open_tools(3);
    purr_share_free(tools[1].x);
    tools[1].x = purr_share_create("two", PURR_SHARE_UNASKED);
    step_tools(60);
    PURR_CHECK(save(0, 1, 100));
    step_tools(60);
    PURR_CHECK(tools[1].count[PURR_SHARE_ASK] == 1 && !tools[1].count[PURR_SHARE_BUILD] && !tools[2].count[PURR_SHARE_BUILD]);
    PURR_CHECK(strcmp(tools[0].note, "waiting for Player 2 to accept your edits") == 0);
    PURR_CHECK(purr_share_say(tools[1].x, PURR_SHARE_ACCEPT, NULL, 0));
    step_tools(200);
    PURR_CHECK(all_run(3, 1));
    // ...whoever's comes next. One player's tool can't build it: nobody runs it.
    tools[1].takes = 0;
    PURR_CHECK(save(2, 2, 100));
    step_tools(60);
    PURR_CHECK(tools[1].count[PURR_SHARE_ASK] == 1 && tools[1].count[PURR_SHARE_BUILD] == 2);
    PURR_CHECK(purr_share_say(tools[1].x, PURR_SHARE_FAILED, (const uint8_t *)"no such file", 12));
    step_tools(60);
    PURR_CHECK(strstr(tools[2].warn, "your edit isn't taken in") && strstr(tools[2].warn, "Player 2 can't take it: no such file"));
    PURR_CHECK(tools[0].count[PURR_SHARE_DROP] == 1 && !tools[0].count[PURR_SHARE_WARN] && all_run(3, 1));
    // One joins with a game no tool runs. It is put in by every tool, and goes in as they leave
    room.peers[1].tool = false;
    say_tools();
    tools[1].takes = 20;
    step_tools(20);
    PURR_CHECK(save(0, 2, 100));
    step_tools(300);
    PURR_CHECK(tools[0].count[PURR_SHARE_SWAP] == 2 && tools[2].count[PURR_SHARE_SWAP] == 2 && all_run(3, 1));
    PURR_CHECK(purr_session_rebuild_wait_of(room.peers[0].s).without == 1u << 1);
    purr_session_leave(room.peers[1].s);
    step_tools(200);
    PURR_CHECK(room.peers[0].game == &builds[2] && room.peers[2].game == &builds[2] && agreed() > 500u);
    close_tools();
}

// A second run of the project that no tool runs has its builds by itself, whichever is the newest
PURR_TEST(consensus_edits_go_in_beside_a_game_no_tool_runs)
{
    open_tools(3);
    purr_share_free(tools[1].x);
    tools[1].x = NULL;
    room.peers[1].tool = false;
    say_tools();
    step_tools(240);
    PURR_CHECK(save(0, 1, 100));
    room.peers[1].next = &builds[1];
    step_tools(200);
    PURR_CHECK(all_run(3, 1) && !tools[0].count[PURR_SHARE_WARN]);
    // Saved twice, and it has the last alone
    PURR_CHECK(save(0, 2, 100));
    step_tools(100);
    PURR_CHECK(tools[2].count[PURR_SHARE_SWAP] == 2 && all_run(3, 1));
    PURR_CHECK(save(0, 0, 100));
    room.peers[1].next = &builds[0];
    step_tools(300);
    PURR_CHECK(all_run(3, 0) && agreed() > 700u);
    close_tools();
}

// A change that isn't sent: whoever has it already says so, and both sides hear what it waits for
PURR_TEST(consensus_edits_that_cannot_be_sent_go_in_once_everyone_has_them)
{
    open_tools(2);
    tools[1].takes = 0;
    step_tools(60);
    PURR_CHECK(save(0, 1, 0));
    step_tools(300);
    PURR_CHECK(tools[1].count[PURR_SHARE_BUILD] == 1 && !tools[1].build_size && !tools[1].count[PURR_SHARE_WARN]);
    step_tools(400);
    PURR_CHECK(strstr(tools[0].warn, "Player 2 didn't get it yet") && strstr(tools[1].warn, "Player 1 changed more of the game"));
    PURR_CHECK(tools[0].count[PURR_SHARE_WARN] == 1 && all_run(2, 0));
    PURR_CHECK(save(1, 1, 0)); // They pulled it, and their own project's build is the same
    step_tools(100);
    PURR_CHECK(all_run(2, 1));
    // One nobody else gets gives way to a save of theirs
    PURR_CHECK(save(0, 2, 0));
    step_tools(30);
    tools[0].takes = 20;
    PURR_CHECK(save(1, 0, 100));
    step_tools(200);
    PURR_CHECK(all_run(2, 0) && agreed() > 700u);
    close_tools();
}

// A player who comes while an edit is under way is sent it too, and one who leaves holds nobody up
PURR_TEST(consensus_edits_reach_who_comes_and_let_go_of_who_leaves)
{
    open_tools(3);
    tools[1].takes = 0;
    step_tools(60);
    PURR_CHECK(save(0, 1, 100));
    step_tools(60);
    PURR_CHECK(!tools[0].count[PURR_SHARE_SWAP]);
    purr_session_leave(room.peers[1].s);
    step_tools(100);
    PURR_CHECK(room.peers[0].game == &builds[1] && room.peers[2].game == &builds[1]);
    PURR_CHECK(tools[1].count[PURR_SHARE_RELEASE] == 1);
    // Alone again, its project's builds are the match's
    purr_session_leave(room.peers[2].s);
    step_tools(60);
    PURR_CHECK(tools[0].count[PURR_SHARE_RELEASE] == 1 && !save(0, 2, 100));
    close_tools();
}
