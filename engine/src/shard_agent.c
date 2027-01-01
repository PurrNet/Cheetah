#include "purr/shard_agent.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "shard_map.h"
#include "purr/net.h"

// See purr/shard_agent.h.

typedef struct target {
    uint32_t shard;
    bool region;
    purr_shard_box box;
} target;

struct purr_shard_agent {
    const purr_game *game;
    const purr_shard_game *api;
    purr_server *server;
    uint32_t shard;
    uint32_t ticks_before;
    uint32_t players;
    uint32_t applied;  // The last batch of instructions applied
    uint32_t reported; // Its world's messages reported, through this number
    // Where its ghosts go, and what it last sent each: by tree root, its bytes' hash
    target *targets;
    uint32_t target_count;
    map64 *sent; // By shard
    map64 *bases; // ...and the bytes it last sent of each tree (a `base *`), what it sends what changed against
    uint32_t sent_room;
    uint64_t *singleton_hashes; // Separate from the complete Entity key domain
    uint64_t ghost_bytes; // Of the GHOSTS it reported
    // Trees whose ARRIVE it handed its server and the server may not have
    // applied yet: not in its world, and not to be dropped from the ghosts
    // their senders keep of them
    map64 arriving;
    map64 owned; // Previous report's live owned keys
    uint32_t sample_stride; // Asked to report where its entities are, every this many: 0 not
    bool fresh;             // Its first report says what it owns and holds
    uint8_t *checkpoint;    // Its world, packed, for the next report
    uint32_t checkpoint_size;
    uint32_t checkpoint_tick; // ...and the tick its journal goes on from
    float busy;               // How busy its server is, as its host last said
};

static map64 *sent_to(purr_shard_agent *a, const uint32_t to)
{
    if (to >= a->sent_room) {
        const uint32_t room = to + 8u;
        map64 *grown = realloc(a->sent, room * sizeof *grown);
        map64 *bases = realloc(a->bases, room * sizeof *bases);
        uint64_t *singletons = realloc(a->singleton_hashes, room * sizeof *singletons);
        if (!grown || !bases || !singletons) purr_out_of_memory();
        memset(singletons + a->sent_room, 0, (room - a->sent_room) * sizeof *singletons);
        a->singleton_hashes = singletons;
        memset(grown + a->sent_room, 0, (room - a->sent_room) * sizeof *grown);
        memset(bases + a->sent_room, 0, (room - a->sent_room) * sizeof *bases);
        a->sent = grown;
        a->bases = bases;
        a->sent_room = room;
    }
    return &a->sent[to];
}

// A tree's bytes as it last sent them a shard
typedef struct base {
    uint32_t size;
    uint8_t data[];
} base;

static void forget_base(map64 *bases, const purr_entity key)
{
    const uint64_t *kept = map_find(bases, key);
    if (!kept) return;
    free((void *)(uintptr_t)*kept);
    map_remove(bases, key);
}

static void free_bases(map64 *bases)
{
    for (uint32_t k = 0; k < bases->room; k++) {
        if (!purr_entity_is_null(bases->keys[k])) free((void *)(uintptr_t)bases->values[k]);
    }
    map_free(bases);
}

purr_shard_agent *purr_shard_agent_create(const purr_game *game, purr_server *server, const uint32_t shard,
                                          const uint32_t ticks_before, const bool fresh)
{
    if (!game || !game->shards || !server) return NULL;
    purr_shard_agent *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->game = game;
    a->api = game->shards;
    a->server = server;
    a->shard = shard;
    a->ticks_before = ticks_before;
    a->players = purr_game_players(game);
    a->fresh = fresh;
    purr_server_carry_packets(server, true);
    return a;
}

void purr_shard_agent_destroy(purr_shard_agent *a)
{
    if (!a) return;
    for (uint32_t i = 0; i < a->sent_room; i++) {
        map_free(&a->sent[i]);
        free_bases(&a->bases[i]);
    }
    free(a->sent);
    free(a->bases);
    free(a->singleton_hashes);
    map_free(&a->arriving);
    map_free(&a->owned);
    free(a->targets);
    free(a->checkpoint);
    free(a);
}

uint32_t purr_shard_agent_tick(const purr_shard_agent *a)
{
    return a->ticks_before + purr_server_tick(a->server);
}

bool purr_shard_agent_checkpointing(const purr_shard_agent *a)
{
    return a->checkpoint != NULL;
}

// ---------------------------------------------------------------------------
// Instructions

// An entity coming here from a region keeps a ghost of it there: what this
// shard sends that one of its ghosts starts from there
static void note_arrival(purr_shard_agent *a, const uint8_t *data, const uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    if (purr_read_u8(&r) != PURR_SHARD_ARRIVE) return;
    const uint32_t from = purr_read_u32(&r);
    purr_read_u32(&r);
    purr_read_u8(&r);
    purr_read_u32(&r);
    purr_read_u32(&r); // The tree's count
    purr_read_u32(&r); // Its root's record's size
    purr_entity root;
    root.birth = purr_read_u64(&r);
    root.lineage = purr_read_u64(&r);
    if (r.failed || from == a->shard || from == PURR_SHARD_ORCHESTRATOR) return;
    map_put(sent_to(a, from), key_of(root), 1u); // Sent, with bytes it doesn't know
    map_put(&a->arriving, key_of(root), 1u);
}

// A shard holds no base for a tree this one sent it what changed of: it's sent whole next
static void note_stale(purr_shard_agent *a, const uint8_t *data, const uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    if (purr_read_u8(&r) != PURR_SHARD_STALE) return;
    const uint32_t from = purr_read_u32(&r);
    purr_read_u32(&r);
    purr_entity root;
    root.birth = purr_read_u64(&r);
    root.lineage = purr_read_u64(&r);
    if (r.failed || from == a->shard || from == PURR_SHARD_ORCHESTRATOR) return;
    uint64_t *had = map_find(sent_to(a, from), key_of(root));
    if (had) *had = 1u; // Sent, with bytes it doesn't know
}

bool purr_shard_agent_apply(purr_shard_agent *a, const uint8_t *data, const uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    if (purr_read_u32(&r) != PURR_SHARD_INSTRUCTIONS) return false;
    const uint32_t batch = purr_read_u32(&r);
    const uint8_t flags = purr_read_u8(&r);
    // Read whole first: bytes that aren't instructions change nothing
    const uint32_t injects = purr_read_u32(&r);
    if (r.failed || injects > (r.size - r.at) / 4u) return false;
    const uint32_t injects_at = r.at;
    for (uint32_t i = 0; i < injects && !r.failed; i++) purr_read_bytes(&r, purr_read_u32(&r));
    const uint32_t admits = purr_read_u32(&r);
    if (r.failed || admits > (r.size - r.at) / 12u) return false;
    const uint32_t admits_at = r.at;
    for (uint32_t i = 0; i < admits; i++) {
        purr_read_u32(&r);
        purr_read_u64(&r);
    }
    uint32_t targets = 0, targets_at = 0;
    if (flags & PURR_SHARD_DO_TARGETS) {
        targets = purr_read_u32(&r);
        if (r.failed || targets > (r.size - r.at) / 53u) return false;
        targets_at = r.at;
        for (uint32_t i = 0; i < targets; i++) purr_read_bytes(&r, 53u);
    }
    const uint32_t stride = flags & PURR_SHARD_DO_SAMPLE ? purr_read_u32(&r) : 0u;
    uint32_t held = 0, held_at = 0;
    if (flags & PURR_SHARD_DO_HELD) {
        held = purr_read_u32(&r);
        if (r.failed || held > (r.size - r.at) / 20u) return false;
        held_at = r.at;
        for (uint32_t i = 0; i < held; i++) {
            purr_read_u32(&r);
            read_entity(&r);
        }
    }
    const uint32_t packets = flags & PURR_SHARD_DO_PACKETS ? purr_read_u32(&r) : 0u;
    const uint8_t *packet_bytes = purr_read_bytes(&r, packets);
    if (r.failed || r.at != r.size) return false;

    if (packets) (void)purr_server_hand_packets(a->server, packet_bytes, packets);
    a->applied = batch;
    if (flags & PURR_SHARD_DO_FROM_START) a->reported = 0;
    // Its checkpoint is of the world as these instructions find it: everything
    // it was handed before applied, and nothing of these yet
    if (flags & PURR_SHARD_DO_CHECKPOINT) {
        const void *world = purr_server_world(a->server);
        const uint32_t n = a->game->pack_world(world, NULL, 0);
        free(a->checkpoint);
        a->checkpoint = purr_alloc(n ? n : 1u);
        a->game->pack_world(world, a->checkpoint, n);
        a->checkpoint_size = n;
        a->checkpoint_tick = purr_shard_agent_tick(a);
    }
    r.at = injects_at;
    for (uint32_t i = 0; i < injects; i++) {
        const uint32_t n = purr_read_u32(&r);
        const uint8_t *message = purr_read_bytes(&r, n);
        note_arrival(a, message, n);
        note_stale(a, message, n);
        if (!purr_server_inject(a->server, message, n)) purr_out_of_memory();
    }
    r.at = admits_at;
    for (uint32_t i = 0; i < admits; i++) {
        const purr_player_id player = {purr_read_u32(&r)};
        const uint64_t cookie = purr_read_u64(&r);
        if (cookie) (void)purr_server_admit(a->server, player, cookie);
        else purr_server_unadmit(a->server, player);
    }
    if (flags & PURR_SHARD_DO_TARGETS) {
        target *kept = purr_alloc_zeroed(targets ? targets : 1u, sizeof *kept);
        r.at = targets_at;
        for (uint32_t i = 0; i < targets; i++) {
            kept[i].shard = purr_read_u32(&r);
            kept[i].region = purr_read_u8(&r) != 0;
            memcpy(kept[i].box.lo, purr_read_bytes(&r, 24u), 24u);
            memcpy(kept[i].box.hi, purr_read_bytes(&r, 24u), 24u);
        }
        // What it sent a shard that's no target any more is forgotten: that one
        // dropped them. What it sent the others goes again whole, as their
        // copies may be older than it knows (after a shard started again), and
        // what they hold that's gone from near them is still dropped.
        for (uint32_t s = 0; s < a->sent_room; s++) {
            bool still = false;
            for (uint32_t i = 0; i < targets; i++) still |= kept[i].shard == s;
            if (!still) {
                map_free(&a->sent[s]);
                free_bases(&a->bases[s]);
                continue;
            }
            for (uint32_t k = 0; k < a->sent[s].room; k++) {
                if (!purr_entity_is_null(a->sent[s].keys[k])) a->sent[s].values[k] = 1u; // Sent, with bytes it doesn't know
            }
        }
        for (uint32_t s = 0; s < a->sent_room; s++) a->singleton_hashes[s] = 0;
        free(a->targets);
        a->targets = kept;
        a->target_count = targets;
    }
    if (flags & PURR_SHARD_DO_SAMPLE) a->sample_stride = stride ? stride : 1u;
    r.at = held_at;
    for (uint32_t i = 0; i < held; i++) {
        const uint32_t holder = purr_read_u32(&r);
        const purr_entity key = read_entity(&r);
        if (holder != a->shard) map_put(sent_to(a, holder), key, 1u);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Ghosts: what it owns near a target's region, against what it last sent

typedef struct border {
    purr_entity *keys;
    uint64_t *hashes;
    uint32_t *at; // Where each tree's bytes are in `bytes`
    uint32_t *sizes;
    uint32_t count, room;
    purr_writer bytes;
} border;

static void take_border(void *context, const purr_entity e, const uint8_t *data, const uint32_t size)
{
    border *b = context;
    if (b->count == b->room) {
        b->room = b->room ? b->room * 2u : 64u;
        b->keys = realloc(b->keys, b->room * sizeof *b->keys);
        b->hashes = realloc(b->hashes, b->room * sizeof *b->hashes);
        b->at = realloc(b->at, b->room * sizeof *b->at);
        b->sizes = realloc(b->sizes, b->room * sizeof *b->sizes);
        if (!b->keys || !b->hashes || !b->at || !b->sizes) purr_out_of_memory();
    }
    b->keys[b->count] = key_of(e);
    const uint64_t hash = purr_hash(data, size);
    b->hashes[b->count] = hash > 1u ? hash : 2u; // 0 is no tree, and 1 one whose bytes aren't known
    b->at[b->count] = b->bytes.size;
    b->sizes[b->count] = size;
    purr_write_bytes(&b->bytes, data, size);
    b->count++;
}

static void free_border(border *b)
{
    free(b->keys);
    free(b->hashes);
    free(b->at);
    free(b->sizes);
    free(b->bytes.data);
}

// What changed of a tree from `was` to `now`, as many bytes of each: runs of
// bytes the same and bytes that changed, these XOR what they were, so a value
// that moved a little is a few bytes (PURR_SHARD_GHOSTS)
static void write_changes(purr_writer *m, const uint8_t *was, const uint8_t *now, const uint32_t size)
{
    for (uint32_t k = 0; k < size;) {
        uint32_t same = 0, changed = 0;
        while (k + same < size && was[k + same] == now[k + same]) same++;
        while (k + same + changed < size && was[k + same + changed] != now[k + same + changed]) changed++;
        if (!changed) return; // The rest is the same
        purr_write_varint(m, same << 3u | (changed < 7u ? changed : 7u));
        if (changed >= 7u) purr_write_varint(m, changed - 7u);
        for (uint32_t i = 0; i < changed; i++) purr_write_u8(m, (uint8_t)(was[k + same + i] ^ now[k + same + i]));
        k += same + changed;
    }
}

// The GHOSTS message for `t`, written into `out` (u32 its shard, u32 size,
// the message), when anything changed: whether it was. A tree it sent the
// target before, whose bytes it knows, goes as what changed of them
static bool ghosts_for(purr_shard_agent *a, const target *t, purr_writer *out)
{
    const void *world = purr_server_world(a->server);
    purr_shard_box near = t->box;
    for (uint32_t k = 0; k < 3u; k++) {
        near.lo[k] -= a->api->range;
        near.hi[k] += a->api->range;
    }
    border b = {.bytes = {.grows = true}};
    purr_writer changes = {.grows = true};
    a->api->border(world, &near, take_border, &b);
    map64 *sent = sent_to(a, t->shard);
    map64 *bases = &a->bases[t->shard];
    purr_writer m = {.grows = true};
    purr_shard_header(&m, PURR_SHARD_GHOSTS, a->shard, 0u);
    const uint32_t count_at = m.size;
    purr_write_u32(&m, 0u);
    uint32_t puts = 0;
    map64 now = {0};
    for (uint32_t i = 0; i < b.count; i++) {
        map_put(&now, b.keys[i], 1u);
        const uint64_t *had = map_find(sent, b.keys[i]);
        if (had && *had == b.hashes[i]) continue;
        const uint8_t *now_bytes = b.bytes.data + b.at[i];
        const uint32_t size = b.sizes[i];
        const uint64_t *kept = map_find(bases, b.keys[i]);
        base *was = kept ? (base *)(uintptr_t)*kept : NULL;
        if (had && *had > 1u && was && was->size == size) {
            const purr_entity root = entity_of(b.keys[i]);
            changes.size = 0;
            write_changes(&changes, was->data, now_bytes, size);
            if (changes.overflow) purr_out_of_memory();
            purr_write_varint(&m, changes.size + 1u);
            purr_write_varint64(&m, root.birth);
            purr_write_u64(&m, root.lineage);
            purr_write_u64(&m, purr_hash(was->data, size));
            purr_write_bytes(&m, changes.data, changes.size);
        } else {
            purr_write_varint(&m, 0u);
            purr_write_bytes(&m, now_bytes, size);
            if (!was || was->size != size) {
                free(was);
                was = purr_alloc(sizeof *was + size);
                was->size = size;
                map_put(bases, b.keys[i], (uint64_t)(uintptr_t)was);
            }
        }
        memcpy(was->data, now_bytes, size);
        map_put(sent, b.keys[i], b.hashes[i]);
        puts++;
    }
    // What it sent before and holds there no more
    uint32_t drops = 0;
    const uint32_t drops_at = m.size;
    purr_write_u32(&m, 0u);
    for (uint32_t i = 0; i < sent->room; i++) {
        const purr_entity key = sent->keys[i];
        if (purr_entity_is_null(key) || map_find(&now, key)) continue;
        if (map_find(&a->arriving, key)) continue; // Here once the server's next tick takes it
        const purr_entity e = entity_of(key);
        purr_write_u64(&m, e.birth);
        purr_write_u64(&m, e.lineage);
        drops++;
    }
    for (uint32_t i = drops_at + 4u; i < m.size; i += 16u) { // Forgotten as sent, now that they're dropped
        purr_reader e = {m.data + i, 16u, 0, false};
        purr_entity dropped;
        dropped.birth = purr_read_u64(&e);
        dropped.lineage = purr_read_u64(&e);
        map_remove(sent, key_of(dropped));
        forget_base(bases, key_of(dropped));
    }
    // The root's singletons, to every region, when they changed
    bool singletons = false;
    if (a->shard == PURR_SHARD_ROOT && a->api->singletons) {
        uint32_t size = 0;
        uint8_t *values = a->api->singletons(world, &size);
        const uint64_t hash = values ? purr_hash(values, size) : 0u;
        const uint64_t had = a->singleton_hashes[t->shard];
        if (values && (!had || had != hash)) {
            purr_write_u8(&m, 1u);
            purr_write_bytes(&m, values, size);
            a->singleton_hashes[t->shard] = hash;
            singletons = true;
        }
        free(values);
    }
    const bool any = puts || drops || singletons;
    if (any) {
        if (m.overflow) purr_out_of_memory();
        purr_shard_patch_u32(m.data + count_at, puts);
        purr_shard_patch_u32(m.data + drops_at, drops);
        if (!singletons) purr_write_u8(&m, 0u);
        if (m.overflow) purr_out_of_memory();
        purr_write_u32(out, t->shard);
        purr_write_u32(out, m.size);
        purr_write_bytes(out, m.data, m.size);
        a->ghost_bytes += m.size;
    }
    free(m.data);
    free(changes.data);
    map_free(&now);
    free_border(&b);
    return any;
}

// ---------------------------------------------------------------------------
// The report

typedef struct listed {
    purr_writer *out;
    uint32_t count;
    const map64 *previous;
    map64 *now;
} listed;

static void list_owned(void *context, const purr_entity e)
{
    listed *l = context;
    map_put(l->now, e, 1u);
    if (l->previous && map_find(l->previous, e)) return;
    write_entity(l->out, e);
    l->count++;
}

static void list_ghost(void *context, const purr_entity e, const int32_t source)
{
    listed *l = context;
    write_entity(l->out, e);
    purr_write_u32(l->out, (uint32_t)source);
    l->count++;
}

static void list_taken(void *context, const uint32_t shard, const uint32_t number)
{
    listed *l = context;
    purr_write_u32(l->out, shard);
    purr_write_u32(l->out, number);
    l->count++;
}

void purr_shard_agent_rebuilt(purr_shard_agent *a, const purr_game *game)
{
    if (!a || !game || !game->shards) return;
    a->game = game;
    a->api = game->shards;
    // What it sent each target, it sends again whole: its bytes may be laid out
    // anew, and the ghosts on their way were dropped
    for (uint32_t s = 0; s < a->sent_room; s++) {
        for (uint32_t k = 0; k < a->sent[s].room; k++) {
            if (!purr_entity_is_null(a->sent[s].keys[k])) a->sent[s].values[k] = 1u; // Sent, with bytes it doesn't know
        }
    }
}

uint64_t purr_shard_agent_ghost_bytes(const purr_shard_agent *a)
{
    return a ? a->ghost_bytes : 0u;
}

void purr_shard_agent_busy(purr_shard_agent *a, const float busy)
{
    if (a) a->busy = isfinite(busy) && busy > 0.0f ? busy : 0.0f;
}

uint8_t *purr_shard_agent_report(purr_shard_agent *a, uint32_t *size)
{
    const void *world = purr_server_world(a->server);
    purr_writer w = {.grows = true};
    purr_write_u32(&w, PURR_SHARD_REPORT);
    purr_write_u32(&w, a->shard);
    purr_write_u32(&w, a->applied);
    purr_write_u32(&w, purr_shard_agent_tick(a));
    purr_write_u32(&w, purr_server_injected(a->server));
    uint32_t busy;
    memcpy(&busy, &a->busy, sizeof busy);
    purr_write_u32(&w, busy);
    purr_shard_status status;
    a->api->status(world, &status);
    purr_write_u32(&w, (uint32_t)status.id);
    purr_write_u32(&w, status.role);
    purr_write_u32(&w, status.owned);
    purr_write_u32(&w, status.ghosts);
    purr_write_u32(&w, status.waiting);
    purr_write_u32(&w, status.outbox);
    purr_write_u32(&w, status.lent);
    purr_write_u64(&w, status.identity_clock);
    // The players connected here
    uint32_t at = w.size, count = 0;
    purr_write_u32(&w, 0u);
    for (uint32_t p = 0; p < a->players; p++) {
        const purr_player_id id = purr_player_from_index((int32_t)p);
        if (!purr_server_connected(a->server, id)) continue;
        purr_write_u32(&w, id.id);
        purr_write_u64(&w, purr_server_cookie(a->server, id));
        count++;
    }
    if (!w.overflow) purr_shard_patch_u32(w.data + at, count);
    // Where each player's entities are
    at = w.size;
    count = 0;
    purr_write_u32(&w, 0u);
    if (a->api->presence && a->players) {
        purr_shard_presence *found = purr_alloc(a->players * sizeof *found);
        const uint32_t n = a->api->presence(world, found, a->players);
        for (uint32_t k = 0; k < n && k < a->players; k++) {
            purr_write_u32(&w, found[k].player.id);
            purr_write_u32(&w, found[k].count);
            purr_write_bytes(&w, found[k].box.lo, 24u);
            purr_write_bytes(&w, found[k].box.hi, 24u);
            count++;
        }
        free(found);
    }
    if (!w.overflow) purr_shard_patch_u32(w.data + at, count);
    // What its world sent since the last report
    at = w.size;
    count = 0;
    purr_write_u32(&w, 0u);
    uint32_t outbox_size = 0;
    uint8_t *outbox = a->api->outbox(world, &outbox_size);
    purr_reader r = {outbox, outbox_size, 0, false};
    purr_shard_outgoing m;
    uint32_t through = a->reported;
    while (outbox && purr_shard_next_outgoing(&r, &m)) {
        if (!m.number || m.number <= a->reported) continue;
        through = m.number > through ? m.number : through;
        purr_write_u32(&w, m.route);
        purr_write_u32(&w, m.target);
        purr_write_u64(&w, m.entity.birth);
        purr_write_u64(&w, m.entity.lineage);
        purr_write_u32(&w, m.number);
        purr_write_u32(&w, m.size);
        purr_write_bytes(&w, m.data, m.size);
        count++;
    }
    free(outbox);
    a->reported = through;
    if (!w.overflow) purr_shard_patch_u32(w.data + at, count);
    // Its ghosts for its neighbours
    at = w.size;
    count = 0;
    purr_write_u32(&w, 0u);
    if (!purr_server_injected(a->server)) map_free(&a->arriving); // Everything handed is in its world
    for (uint32_t i = 0; i < a->target_count; i++) count += ghosts_for(a, &a->targets[i], &w) ? 1u : 0u;
    if (!w.overflow) purr_shard_patch_u32(w.data + at, count);
    // Where its entities are, when asked
    purr_write_u8(&w, a->sample_stride ? 1u : 0u);
    if (a->sample_stride) {
        purr_shard_box spread = {{0}, {0}};
        a->api->load(world, &spread);
        purr_write_bytes(&w, spread.lo, 24u);
        purr_write_bytes(&w, spread.hi, 24u);
        const uint32_t capacity = 4096u;
        double (*points)[3] = malloc(capacity * sizeof *points);
        if (!points) purr_out_of_memory();
        const uint32_t n = a->api->sample(world, a->sample_stride, points, capacity);
        purr_write_u32(&w, n);
        for (uint32_t i = 0; i < n; i++) purr_write_bytes(&w, points[i], sizeof points[i]);
        free(points);
        a->sample_stride = 0;
    }
    // Newly owned keys; all of them after a checkpoint, and current ghosts once.
    purr_write_u8(&w, a->api->owned ? 1u : 0u);
    if (a->api->owned) {
        at = w.size;
        purr_write_u32(&w, 0u);
        map64 now = {0};
        listed l = {&w, 0u, a->fresh ? NULL : &a->owned, &now};
        a->api->owned(world, list_owned, &l);
        map_free(&a->owned);
        a->owned = now;
        if (!w.overflow) purr_shard_patch_u32(w.data + at, l.count);
    }
    purr_write_u8(&w, a->fresh && a->api->ghosts ? 1u : 0u);
    if (a->fresh && a->api->ghosts) {
        at = w.size;
        purr_write_u32(&w, 0u);
        listed l = {&w, 0u, NULL, NULL};
        a->api->ghosts(world, list_ghost, &l);
        if (!w.overflow) purr_shard_patch_u32(w.data + at, l.count);
        // ...and what it took of the others' messages
        at = w.size;
        purr_write_u32(&w, 0u);
        l.count = 0u;
        if (a->api->taken) a->api->taken(world, list_taken, &l);
        if (!w.overflow) purr_shard_patch_u32(w.data + at, l.count);
    }
    a->fresh = false;
    purr_write_u8(&w, a->checkpoint ? 1u : 0u);
    if (a->checkpoint) {
        purr_write_u32(&w, a->checkpoint_tick);
        purr_write_u32(&w, a->checkpoint_size);
        purr_write_bytes(&w, a->checkpoint, a->checkpoint_size);
        free(a->checkpoint);
        a->checkpoint = NULL;
    }
    uint32_t packets = 0;
    const uint8_t *carried = purr_server_carried_packets(a->server, &packets);
    purr_write_u32(&w, packets);
    purr_write_bytes(&w, carried, packets);
    if (w.overflow) purr_out_of_memory();
    *size = w.size;
    return w.data;
}
