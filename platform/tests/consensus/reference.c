#include "reference.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/platform.h"
#include "purr/sha256.h"
#include "purr/time.h"

// Protocol 30, as in tests/test_session_packets.c. Arrivals already account for uplink loss,
// delay and reordering. The server sends downloads over a clean loopback to caught-up peers.
enum { CLIENT = 5, SERVER = 6, BYE = 7, COMMAND = 9, UPLOAD = 10, DOWNLOAD = 11 };
_Static_assert(CR_INLINE_LIMIT == PURR_COMMAND_BYTES && CR_PART == PURR_NET_MTU - 200u, "protocol 30");
_Static_assert(CR_LARGE_BYTES <= 32 * CR_PART, "part mask");

typedef struct transfer {
    uint32_t number, size, mask;
    uint8_t bytes[CR_LARGE_BYTES];
} transfer;

typedef struct peer {
    purr_transport wire;
    uint64_t cookie;
    uint32_t nonce;
    transfer own, down;
    uint32_t acked;
    uint8_t digest[32];
} peer;

static bool part(transfer *t, const cr_upload *u)
{
    if (!u->number || u->size <= CR_INLINE_LIMIT || u->size > CR_LARGE_BYTES || !u->data ||
        u->index > (u->size - 1u) / CR_PART) return false;
    const uint32_t at = u->index * CR_PART, left = u->size - at;
    if (u->length != (left < CR_PART ? left : CR_PART)) return false;
    if (u->number != t->number) {
        t->number = u->number;
        t->size = u->size;
        t->mask = 0;
    }
    if (u->size != t->size) return false;
    const uint32_t bit = 1u << u->index;
    if (t->mask & bit) return !memcmp(t->bytes + at, u->data, u->length);
    memcpy(t->bytes + at, u->data, u->length);
    t->mask |= bit;
    return true;
}

static uint64_t tag(const peer *p)
{
    return p->cookie ^ purr_hash_end(PURR_HASH_START ^ (p->nonce * UINT64_C(0x9E3779B97F4A7C15)));
}

static bool send_arrival(purr_server *server, peer *p, const cr_arrival *a, double now)
{
    uint8_t bytes[PURR_NET_MTU];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    if (a->payload.size > CR_BYTES) return false;
    if (a->kind == CR_JOIN) {
        p->acked = p->own.number = p->down.number = 0;
        const uint8_t assets[32] = {0};
        purr_write_u16(&w, 0x5449u);
        purr_write_u8(&w, 36); // PROTOCOL
        purr_write_u8(&w, 1); // HELLO
        purr_write_u64(&w, purr_game_api.hash);
        purr_write_bytes(&w, purr_game_simulation(&purr_game_api), 32);
        purr_write_u32(&w, ++p->nonce);
        purr_write_u16(&w, 0);
        purr_write_u64(&w, p->cookie); // Reclaim this slot on rejoin.
        purr_write_u8(&w, 0);
        purr_write_bytes(&w, assets, sizeof assets);
        purr_write_u16(&w, PURR_NET_MTU);
        if (w.overflow) return false;
        p->wire.send(p->wire.self, purr_loopback_address(1), bytes, w.size);
        purr_server_update(server, now);
        p->cookie = purr_server_cookie(server, purr_player_from_index((int32_t)a->player));
        if (!p->cookie) return false;
        w.size = 0;
    }

    if (p->nonce != a->connection + 1u) return false;
    purr_write_u16(&w, 0x5449u);
    const uint8_t type = a->kind == CR_LEAVE ? BYE : a->kind == CR_COMMAND ? COMMAND :
                         a->kind == CR_UPLOAD ? UPLOAD : CLIENT;
    purr_write_u8(&w, 0x80u | type);
    purr_write_u64(&w, tag(p));
    if (a->kind == CR_UPLOAD) {
        const cr_upload *u = &a->upload;
        if (!part(&p->own, u)) return false;
        purr_write_varint(&w, u->number);
        purr_write_varint(&w, a->sequence);
        purr_write_varint(&w, u->size);
        purr_write_varint(&w, u->index);
        purr_write_u16(&w, (uint16_t)u->length);
        purr_write_bytes(&w, u->data, u->length);
    } else if (a->kind == CR_COMMAND) {
        purr_write_varint(&w, a->sequence);
        purr_write_varint(&w, a->payload.size);
        purr_write_bytes(&w, a->payload.data, a->payload.size);
    } else if (a->kind == CR_INPUT || a->kind == CR_JOIN) {
        // A CLIENT with no input is the reply to WELCOME. Use a past ack for a late sample
        // so its tick, encoded relative to the ack, is unchanged on its way into the server.
        const uint32_t tick = purr_server_tick(server);
        const uint32_t ack = a->kind == CR_INPUT && a->tick < tick ? a->tick : tick;
        purr_write_u16(&w, (uint16_t)tick);
        purr_write_u16(&w, 0);
        purr_write_u8(&w, a->kind == CR_INPUT ? 1u << 6 : 0u);
        purr_write_varint(&w, ack);
        purr_write_u8(&w, 0);
        if (a->kind == CR_INPUT) {
            purr_write_varint(&w, a->tick - ack);
            purr_write_bytes(&w, a->payload.data, a->payload.size);
        }
    } else if (a->kind != CR_LEAVE) return false;
    if (w.overflow) return false;
    p->wire.send(p->wire.self, purr_loopback_address(1), bytes, w.size);
    return true;
}

// Each CLIENT acknowledges one complete download. The sender already has its own bytes
// and learns their room number in SERVER. Other players have to collect every DOWNLOAD.
static bool receive_download(peer *p, purr_reader *r, uint32_t tick)
{
    if (purr_read_u16(r) != 0x5449u) return false;
    const uint8_t type = purr_read_u8(r);
    if (type != (0x80u | SERVER) && type != (0x80u | DOWNLOAD)) return true;
    if (purr_read_u64(r) != tag(p)) return false;
    uint32_t number;
    const transfer *t;
    if (type == (0x80u | SERVER)) {
        enum { HELD = 1, HAS_UPLOAD = 2, WAITED = 4, PART = 1, WHOLE = 2 };
        purr_read_u16(r);
        purr_read_u16(r);
        const uint8_t flags = purr_read_u8(r);
        if (!(flags & HAS_UPLOAD)) return !r->failed;
        if (flags & HELD) purr_read_varint(r);
        purr_read_varint(r); // Server tick.
        purr_read_varint(r); // Newest input relative to it.
        if (flags & WAITED) purr_read_varint(r);
        const uint8_t state = purr_read_u8(r);
        if (state == PART) return true;
        if (state != WHOLE || !p->own.number || purr_read_varint(r) != p->own.number) return false;
        number = purr_read_varint(r);
        if (r->failed) return false;
        if (!number || number <= p->acked) return true;
        t = &p->own;
    } else {
        cr_upload u;
        u.number = purr_read_varint(r);
        u.size = purr_read_varint(r);
        u.index = purr_read_varint(r);
        u.length = purr_read_u16(r);
        u.data = purr_read_bytes(r, u.length);
        if (r->failed || r->at != r->size || !part(&p->down, &u)) return false;
        number = u.number;
        if (number <= p->acked) return true;
        t = &p->down;
    }
    const uint32_t pieces = (t->size + CR_PART - 1u) / CR_PART;
    if (t->mask != (uint32_t)((UINT64_C(1) << pieces) - 1u)) return true;
    purr_sha256_of(t->bytes, t->size, p->digest);
    p->acked = number;
    uint8_t packet[32];
    purr_writer w = {packet, sizeof packet, 0, false, false};
    purr_write_u16(&w, 0x5449u);
    purr_write_u8(&w, 0x80u | CLIENT);
    purr_write_u64(&w, tag(p));
    purr_write_u16(&w, (uint16_t)tick);
    purr_write_u16(&w, 0);
    purr_write_u8(&w, 8); // CLIENT_PKT_DOWNLOAD
    purr_write_varint(&w, tick);
    purr_write_u8(&w, 0);
    purr_write_varint(&w, number);
    purr_write_varint(&w, 0); // Whole.
    if (w.overflow) return false;
    p->wire.send(p->wire.self, purr_loopback_address(1), packet, w.size);
    return true;
}

typedef struct reference {
    peer peers[CR_PLAYERS];
    purr_world one, pool;
    const purr_jobs *jobs;
    cr_frame *frames;
    uint64_t *hashes;
    cr_stats *stats;
    uint32_t active, next, ticks, published;
    cr_payload last[CR_PLAYERS];
    void *base, *input;
    bool failed;
} reference;

void cr_reference_clear(cr_frame *frames, uint32_t ticks)
{
    if (!frames) return;
    for (uint32_t t = 0; t < ticks; t++) {
        cr_frame *f = &frames[t];
        for (uint32_t i = 0; i < f->command_count && i < CR_COMMANDS; i++) {
            cr_attachment *a = &f->commands[i].attachment;
            free((void *)a->data);
            a->data = NULL;
        }
    }
}

// Protocol 30 appends downloads in command order. Match every reference exactly once,
// independently of the trace, before the journal callback's storage goes away.
static bool attachment(reference *ref, purr_reader *tail, cr_attachment *a)
{
    if (a->number != ref->published + 1u || !a->number || a->size > CR_LARGE_BYTES ||
        purr_read_u32(tail) != a->number || purr_read_u32(tail) != a->size) return false;
    const uint8_t *bytes = purr_read_bytes(tail, a->size);
    if (!bytes) return false;
    purr_sha256_of(bytes, a->size, a->digest);
    for (uint32_t p = 0; p < CR_PLAYERS; p++) {
        if (!(ref->active & (1u << p))) continue;
        const peer *player = &ref->peers[p];
        if (player->acked != a->number || memcmp(player->digest, a->digest, sizeof a->digest)) return false;
    }
    uint8_t *copy = malloc(a->size);
    if (!copy) return false;
    memcpy(copy, bytes, a->size);
    a->data = copy;
    ref->published++;
    return true;
}

// Decode before replay, using the pre-tick world as the base for the generated input codec.
// The server omits repeated samples and marks missing ones separately. Preserve that distinction.
static bool decisions(reference *ref, uint32_t tick, const uint8_t *record, uint32_t size)
{
    enum { EVENTS = 1, INPUTS = 2, LATE = 4, COMMANDS = 8 };
    purr_reader head = {record, size, 0, false};
    if (purr_read_u32(&head) != tick) return false;
    const uint32_t length = purr_read_u32(&head);
    const uint8_t *data = purr_read_bytes(&head, length);
    uint32_t downloads = purr_read_u32(&head);
    if (!data || head.failed || downloads > CR_COMMANDS) return false;
    purr_reader r = {data, length, 0, false};
    ref->hashes[tick] = purr_read_u64(&r);
    const uint8_t parts = purr_read_u8(&r);
    if (parts & ~(EVENTS | INPUTS | LATE | COMMANDS)) return false;
    cr_frame *f = &ref->frames[tick];
    *f = (cr_frame){.tick = tick};
    if (parts & EVENTS) f->event_count = purr_read_varint(&r);
    if (f->event_count > 2 * CR_PLAYERS) return false;
    for (uint32_t i = 0; i < f->event_count; i++) {
        const uint8_t kind = purr_read_u8(&r);
        const uint32_t player = purr_read_varint(&r);
        if (player >= CR_PLAYERS || (kind != 1 && kind != 2)) return false;
        f->events[i] = (cr_event){kind == 1 ? CR_JOIN : CR_LEAVE, player};
        if (kind == 1) ref->active |= 1u << player;
        else ref->active &= ~(1u << player);
        ref->last[player].size = 0;
    }
    f->active = ref->active;
    const uint32_t changed = parts & INPUTS ? purr_read_varint(&r) : 0;
    if (parts & LATE) f->late = purr_read_varint(&r);
    if (r.failed || ((changed | f->late) & ~f->active) || (changed & f->late)) return false;
    const uint32_t n = !(parts & INPUTS) ? 0 : (parts & COMMANDS) ? purr_read_varint(&r) : r.size - r.at;
    const uint8_t *packed = purr_read_bytes(&r, n);
    if (!packed) return false;
    purr_bits b = {(uint8_t *)packed, n, 0, false};
    for (uint32_t p = 0; p < CR_PLAYERS; p++) {
        if (!((f->active & ~f->late) & (1u << p))) continue;
        cr_payload *last = &ref->last[p];
        if (changed & (1u << p)) {
            purr_game_api.world_input(&ref->one, p, ref->base);
            purr_game_api.read_input_delta_bits(&b, ref->base, ref->input);
            if (b.overflow) return false;
            *last = (cr_payload){0};
            last->size = purr_game_api.write_input(ref->input, last->data, CR_BYTES);
        }
        if (!last->size) return false;
        f->inputs[p] = *last;
    }
    if ((b.bit + 7u) / 8u != n) return false;
    if (parts & COMMANDS) f->command_count = purr_read_varint(&r);
    if (f->command_count > CR_COMMANDS) return false;
    for (uint32_t i = 0; i < f->command_count; i++) {
        cr_command *cmd = &f->commands[i];
        cmd->player = purr_read_varint(&r);
        cmd->sequence = purr_read_varint(&r);
        const uint32_t amount = purr_read_varint(&r);
        if (r.failed || !amount || cmd->player >= CR_PLAYERS || !cmd->sequence) return false;
        if (amount > CR_INLINE_LIMIT) {
            cmd->attachment.number = purr_read_varint(&r);
            cmd->attachment.size = amount;
            if (r.failed || !downloads || !attachment(ref, &head, &cmd->attachment)) return false;
            downloads--;
        } else {
            if (amount > CR_BYTES) return false;
            const uint8_t *bytes = purr_read_bytes(&r, amount);
            if (!bytes) return false;
            cmd->payload.size = amount;
            memcpy(cmd->payload.data, bytes, amount);
        }
    }
    return !r.failed && r.at == r.size && !downloads && !head.failed && head.at == size;
}

// Exercise the reader independently of the generated command codec. The one large
// command below is just over the inline boundary and one player has acknowledged it.
static bool read_case(reference *ref, const uint8_t *bytes, uint32_t size)
{
    const bool ok = decisions(ref, 0, bytes, size);
    cr_reference_clear(ref->frames, 1);
    return ok;
}

bool cr_reference_cases(void)
{
    enum { LENGTH = CR_INLINE_LIMIT + 1 };
    uint8_t frame[32], record[LENGTH + 64];
    purr_writer f = {frame, sizeof frame, 0, false, false};
    purr_write_u64(&f, 0);
    purr_write_u8(&f, 4 | 8); // Missing input and commands.
    purr_write_varint(&f, 1);
    purr_write_varint(&f, 1);
    purr_write_varint(&f, 0); // Player.
    purr_write_varint(&f, 1); // Sequence.
    purr_write_varint(&f, LENGTH);
    purr_write_varint(&f, 1); // Download.
    purr_writer w = {record, sizeof record, 0, false, false};
    purr_write_u32(&w, 0);
    purr_write_u32(&w, f.size);
    purr_write_bytes(&w, frame, f.size);
    const uint32_t count = w.size;
    purr_write_u32(&w, 1);
    purr_write_u32(&w, 1);
    purr_write_u32(&w, LENGTH);
    uint8_t *bytes = purr_write_space(&w, LENGTH);
    if (f.overflow || w.overflow || !bytes) return false;
    memset(bytes, 0xa5, LENGTH);
    cr_frame out = {0};
    uint64_t hash;
    reference *ref = calloc(1, sizeof *ref);
    if (!ref) return false;
    ref->frames = &out;
    ref->hashes = &hash;
    ref->active = 1;
    ref->peers[0].acked = 1;
    purr_sha256_of(bytes, LENGTH, ref->peers[0].digest);
    bool ok = read_case(ref, record, w.size) && !read_case(ref, record, w.size); // Never reuse a number.
    ref->published = 0;
    ok = ok && !read_case(ref, record, w.size - 1u);
    const uint32_t corrupt[] = {count, count + 4u, count + 8u, w.size - 1u};
    for (uint32_t i = 0; ok && i < sizeof corrupt / sizeof *corrupt; i++) {
        record[corrupt[i]] ^= 1u; // Missing entry, wrong number, wrong length, changed bytes.
        ok = !read_case(ref, record, w.size);
        record[corrupt[i]] ^= 1u;
    }
    ok = ok && read_case(ref, record, w.size);
    free(ref);
    if (!ok) fputs("reference command journal cases failed\n", stderr);
    return ok;
}

static bool replay(purr_world *world, const purr_jobs *jobs, uint32_t tick, const uint8_t *record,
                   uint32_t size, uint64_t *elapsed)
{
    uint64_t expected, actual;
    const uint64_t start = purr_time_now_ns();
    const purr_replay_result result = purr_replay_check(&purr_game_api, world, record, size, jobs, &expected, &actual);
    *elapsed += purr_time_now_ns() - start;
    if (result == PURR_REPLAY_SAME) return true;
    fprintf(stderr, "reference replay tick %u (%u threads): expected %016" PRIx64 ", got %016" PRIx64 "\n",
            tick, jobs ? jobs->threads : 1u, expected, actual);
    return false;
}

static void journal(void *user, uint32_t tick, const uint8_t *record, uint32_t size)
{
    reference *ref = user;
    cr_stats *stats = ref->stats;
    if (ref->failed) return;
    if (tick >= ref->ticks || tick != ref->next || !decisions(ref, tick, record, size)
        || !replay(&ref->one, NULL, tick, record, size, &stats->serial_ns)
        || !replay(&ref->pool, ref->jobs, tick, record, size, &stats->pool_ns)) {
        fprintf(stderr, "reference journal failure at tick %u (expected %u)\n", tick, ref->next);
        ref->failed = true;
        return;
    }
    for (uint32_t i = 0; i < size; i++)
        stats->journal_digest = (stats->journal_digest ^ record[i]) * UINT64_C(1099511628211);
    stats->journal_bytes += size;
    ref->next++;
}

bool cr_reference(uint32_t seed, const cr_arrival *arrivals, uint32_t count, uint32_t ticks,
                  cr_frame *frames, uint64_t *hashes, cr_stats *stats)
{
    if (!ticks || ticks > UINT32_MAX / CR_STEP || purr_game_players(&purr_game_api) != CR_PLAYERS
        || !purr_game_api.read_input_delta_bits || !purr_game_api.world_input) return false;
    *stats = (cr_stats){.journal_digest = UINT64_C(14695981039346656037)};
    bool ok = false;
    purr_loopback *net = purr_loopback_create(seed);
    if (!net) return false;
    reference *ref = calloc(1, sizeof *ref);
    purr_server *server = NULL;
    if (!ref) goto done;
    ref->jobs = purr_platform_jobs();
    ref->frames = frames;
    ref->hashes = hashes;
    ref->stats = stats;
    ref->ticks = ticks;
    ref->base = malloc(purr_game_api.input_size);
    ref->input = malloc(purr_game_api.input_size);
    if (!ref->base || !ref->input) goto done;
    server = purr_server_create(&(purr_server_desc){
        .game = &purr_game_api, .tick_rate = CR_RATE, .seed = seed, .jobs = ref->jobs,
        .transports = {purr_loopback_endpoint(net, 1)}, .journal_user = ref, .journal = journal}, 0);
    if (!server) goto done;
    stats->start_hash = purr_game_api.hash_world(purr_server_world(server));
    purr_world_copy(&ref->one, purr_server_world(server));
    purr_world_copy(&ref->pool, purr_server_world(server));
    peer *peers = ref->peers;
    for (uint32_t p = 0; p < CR_PLAYERS; p++) peers[p].wire = purr_loopback_endpoint(net, 2 + p);
    uint32_t next = 0;
    for (uint32_t t = 0; t < ticks; t++) {
        // Close before handing the server any arrival exactly on the deadline.
        while (next < count && arrivals[next].at < (t + 1u) * CR_STEP) {
            const cr_arrival *a = &arrivals[next];
            if (a->player >= CR_PLAYERS || (next && a->at < arrivals[next - 1u].at)) goto done;
            const double now = (double)a->at / (CR_STEP * CR_RATE);
            purr_loopback_set_time(net, now);
            if (!send_arrival(server, &peers[a->player], a, now)) goto done;
            next++;
        }
        const double deadline = (double)(t + 1u) / CR_RATE;
        purr_loopback_set_time(net, deadline);
        purr_server_update(server, deadline);
        if (ref->failed || ref->next != t + 1u) goto done;
        // A complete download can be acknowledged for the following tick at the earliest.
        for (uint32_t p = 0; p < CR_PLAYERS; p++) {
            const purr_transport *wire = &peers[p].wire;
            purr_address from;
            uint8_t data[PURR_NET_MTU];
            uint32_t size;
            while ((size = wire->receive(wire->self, &from, data, sizeof data))) {
                purr_reader packet = {data, size, 0, false};
                if (!receive_download(&peers[p], &packet, t + 1u)) goto done;
            }
        }
    }
    const purr_world *finish = purr_server_world(server);
    stats->winner = finish->Race.winner.id;
    stats->score = finish->Race.best;
    ok = next == count && hashes[ticks - 1u] == purr_game_api.hash_world(finish);
done:
    if (server) {
        purr_world_free(&ref->pool);
        purr_world_free(&ref->one);
        purr_server_destroy(server);
    }
    if (ref) {
        free(ref->input);
        free(ref->base);
        free(ref);
    }
    purr_loopback_destroy(net);
    return ok;
}
