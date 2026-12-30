#pragma once

// Include once, after the generated game header, in a WASM reactor. One
// instance owns one match. The trusted service owns routing and admission.
#include "purr/hosting.h"
#include "purr/recording.h"
#include "purr/storage.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#if defined(PURR_MANAGED_TEST)
// A native test's fake host (compiler/tests/e2e/managed_store_test.c): the
// host's imports are the test's functions, and the module's exports ones it calls
#define PURR_MANAGED_EXPORT(name)
#define PURR_MANAGED_IMPORT(name)
#elif defined(__wasm__)
#define PURR_MANAGED_EXPORT(name) __attribute__((export_name(#name)))
#define PURR_MANAGED_IMPORT(name) __attribute__((import_module("purr_host"), import_name(#name)))
#else
#error "managed_run.h is for sandboxed WASM server builds"
#endif
PURR_MANAGED_IMPORT(send) extern void purr_managed_send(uint32_t peer, const void *data, uint32_t size);
PURR_MANAGED_IMPORT(entropy) extern uint64_t purr_managed_entropy(void);
#ifdef PURR_MANAGED_TEST
// The test's to set: a native link has no weak symbol every system resolves
static void (*purr_server_entry)(purr_hosting_desc *host);
static uint32_t (*purr_managed_write_save)(const void *world, uint8_t *out, uint32_t capacity);
static bool (*purr_managed_read_save)(void *world, const uint8_t *data, uint32_t size);
#else
extern void purr_server_entry(purr_hosting_desc *host) __attribute__((weak));
// Optional game-owned durable payload. Both callbacks must be supplied together.
// The default is an exact-release world checkpoint, with no upgrade guarantee.
extern uint32_t purr_managed_write_save(const void *world, uint8_t *out, uint32_t capacity) __attribute__((weak));
extern bool purr_managed_read_save(void *world, const uint8_t *data, uint32_t size) __attribute__((weak));
#endif

static purr_server *purr_managed_server;
static purr_server_desc purr_managed_description;
static double purr_managed_now;
static bool purr_managed_ended;
static uint8_t *purr_managed_out;

// Bytes the module gives the host, there until the next call that gives any
PURR_MANAGED_EXPORT(purr_managed_bytes) const uint8_t *purr_managed_bytes(void) { return purr_managed_out; }

static uint32_t purr_managed_give(uint8_t *bytes, const uint32_t size)
{
    free(purr_managed_out);
    purr_managed_out = bytes;
    return bytes ? size : 0u;
}

// ---------------------------------------------------------------------------
// The server's store (Storage in match code: purr/storage.h), kept by a host
// that offers one (purr_managed_store). What the match asks goes to the host as
// bytes it takes after each call (purr_managed_store_requests), and the host
// answers loads and listings whenever it has read them, before an update
// (purr_managed_stored): input to the match, given to ticks in the order they
// were asked, as a standard host's files are. A host that offers none, as one
// older than the store, leaves the match keeping nothing: saves go nowhere and
// every load finds nothing.

static bool purr_managed_keeps;     // The host offered its store
static bool purr_managed_dropping;  // A server a restore replaced stops: what it never handed over is nobody's
static purr_writer purr_managed_asked = {.grows = true}; // Requests the host hasn't taken, after their count
static uint32_t purr_managed_asked_count;
// Ids, which name a load or a listing to the host: its server's number on from `base`, the ids of the servers before
static uint64_t purr_managed_id_base, purr_managed_id_last;

static void purr_managed_keep(void *user, const purr_storage *requests, const uint64_t number)
{
    (void)user;
    if (purr_managed_dropping) return;
    purr_writer *w = &purr_managed_asked;
    if (!w->size) purr_write_u32(w, 0u); // The count, written as the host takes them
    uint64_t answered = 0;
    for (uint32_t i = 0; i < requests->count; i++) {
        const purr_storage_request *r = &requests->items[i];
        uint64_t id = 0;
        if (r->kind == PURR_STORAGE_LOAD || r->kind == PURR_STORAGE_LIST) {
            id = purr_managed_id_base + number + answered++ + 1u;
            if (id > purr_managed_id_last) purr_managed_id_last = id;
        }
        purr_write_u8(w, (uint8_t)r->kind);
        purr_write_u64(w, id);
        purr_write_u16(w, (uint16_t)r->key_size);
        if (r->key_size) purr_write_bytes(w, requests->bytes + r->key, r->key_size); // A tick that lists "" has no bytes
        purr_write_u32(w, r->data_size);
        if (r->data_size) purr_write_bytes(w, requests->bytes + r->data, r->data_size);
        purr_managed_asked_count++;
    }
    if (w->overflow) purr_out_of_memory();
}

static const purr_storage_host purr_managed_store_host = {.keep = purr_managed_keep};

static const purr_storage_host *purr_managed_store_of(void)
{
    return purr_managed_keeps ? &purr_managed_store_host : NULL;
}

// A server was made, which asks nothing until its first tick ends: its loads and listings' ids go on from the last one
// given, so the answer to one of a server it replaced names none of its
static void purr_managed_store_began(void)
{
    purr_managed_id_base = purr_managed_id_last;
}

// The host keeps the match's store, and speaks `version` of these calls (this
// module's is 1). Before the call that makes the match's server
// (purr_managed_init, or a shard's). The version the module speaks with it, or
// 0: version 0, or a server made already, which keeps nothing.
PURR_MANAGED_EXPORT(purr_managed_store) uint32_t purr_managed_store(const uint32_t version)
{
    if (!version || purr_managed_server) return 0;
    purr_managed_keeps = true;
    return 1;
}

// What the match asked of the store since the host last took it, in
// purr_managed_bytes(): u32 the count, then each request's u8 kind (1 save, 2
// load, 3 delete, 4 list), u64 its id (a load's or a listing's, which its
// answer names; 0 for a save or a delete), u16 and its key (a listing's
// prefix: 0 to 256 bytes, the others' 1 to 256), u32 and its data (a save's
// value, at most 32 MiB; the key a listing goes on after, at most 256 bytes;
// nothing for the others), little-endian. In the order the match asked them,
// which the host carries them out in. Its size, 0 for nothing asked.
PURR_MANAGED_EXPORT(purr_managed_store_requests) uint32_t purr_managed_store_requests(void)
{
    if (!purr_managed_asked_count) return purr_managed_give(NULL, 0);
    purr_writer *w = &purr_managed_asked;
    for (uint32_t k = 0; k < 4u; k++) w->data[k] = (uint8_t)(purr_managed_asked_count >> (8u * k));
    const uint32_t size = purr_managed_give(w->data, w->size);
    *w = (purr_writer){.grows = true};
    purr_managed_asked_count = 0;
    return size;
}

// The host's answer to the load or listing with this id: its outcome (0
// nothing kept under the key, a load's alone; 1 found; 2 couldn't be read or
// listed), and `size` bytes at `data`: a found load's value, or a listing's
// keys, each a varint (7 bits a byte, the lowest first) of its size and its
// bytes, sorted by their bytes, past the request's `after`, starting with its
// prefix, 1,024 at the most; `more` 1 where keys past the last were left out,
// with 1,024 given. 1 where it's taken, to go to a tick once the answers asked
// before it are in. 0, with nothing changed, for an id the module never gave,
// gave a server since replaced or has the answer of, and an answer that isn't
// one (purr_storage_answer). Between other calls, as many as the host has. The
// host answers every id it's given, 2 where it has nothing else to say (it
// couldn't read it, or took more than it has room for): a tick takes no answer
// past one still to come, so an id never answered holds back every later one.
PURR_MANAGED_EXPORT(purr_managed_stored)
uint32_t purr_managed_stored(const double id, const uint32_t outcome, const uint8_t *data, const uint32_t size,
                             const uint32_t more)
{
    if (!purr_managed_server || !purr_managed_keeps || more > 1u || !(id >= 1.0 && id <= 9007199254740992.0)) return 0;
    const uint64_t n = (uint64_t)id;
    if ((double)n != id || n <= purr_managed_id_base || n > purr_managed_id_last) return 0;
    return purr_server_store_answer(purr_managed_server, n - purr_managed_id_base - 1u, outcome, data, size, more != 0);
}

// ---------------------------------------------------------------------------
// The match recorded (purr/recording.h), for a host that keeps recordings
// (purr_managed_recording): what a build of the same simulation runs the
// match again from, tick for tick. Off unless the host offers: a host older
// than these calls, or one that doesn't call them, runs the module as it ran
// one without them, and nothing is kept. The bytes wait in the module until
// the host takes them (purr_managed_recorded), so a host that offers takes
// them as it goes: after each update, or every few. A recording has no
// player's identity or address in it: players are their indexes.

static bool purr_managed_records;                           // The host offered to keep it
static purr_writer purr_managed_recorded_bytes = {.grows = true}; // What it hasn't taken
static uint32_t purr_managed_recorded_part;                 // Which recording they're of, from 1
static bool purr_managed_recorded_ended;

static void purr_managed_recorded_tick(void *user, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    (void)user;
    (void)tick;
    if (purr_managed_recorded_ended) return;
    purr_recording_write_tick(&purr_managed_recorded_bytes, record, size);
    if (purr_managed_recorded_bytes.overflow) purr_out_of_memory();
}

// A server was made: its match is a recording of its own from its world as it is, and what the host hadn't taken of
// the server it replaces is let go with it (as what that one asked of the store is)
static void purr_managed_recorded_began(const uint32_t said_rate)
{
    if (!purr_managed_records || !purr_managed_server) return;
    purr_writer *w = &purr_managed_recorded_bytes;
    w->size = 0;
    w->overflow = false;
    purr_managed_recorded_ended = false;
    purr_managed_recorded_part++;
    const uint32_t rate = said_rate ? said_rate : purr_game_api.tick_rate ? purr_game_api.tick_rate : 60u;
    if (!purr_recording_write_head(w, PURR_RECORDING_STREAMED, &purr_game_api, purr_server_world(purr_managed_server),
                                   purr_server_tick(purr_managed_server), rate, 0u, NULL, 0u)) purr_out_of_memory();
}

// The host keeps the match's recording, and speaks `version` of these calls
// (this module's is 1). Before the call that makes the match's server
// (purr_managed_init). The version the module speaks with it, or 0: version
// 0, a server made already, or a sharded game's module, whose shards keep
// journals of their own (purr_managed_journal).
PURR_MANAGED_EXPORT(purr_managed_recording) uint32_t purr_managed_recording(const uint32_t version)
{
#ifdef PURR_GAME_SHARDED
    (void)version;
    return 0;
#else
    if (!version || purr_managed_server) return 0;
    purr_managed_records = true;
    return 1;
#endif
}

// What was recorded since the host last took it, in purr_managed_bytes(): its
// size, 0 for nothing. The bytes of one recording, taken in order and put end
// to end, are a file purr replays (`--replay-match`, purr_timeline_load): the
// first has its head and starting world, and each tick after adds its record.
// Kept so far, they replay up to their last whole tick, so a host that stops
// loses only what it hadn't taken.
PURR_MANAGED_EXPORT(purr_managed_recorded) uint32_t purr_managed_recorded(void)
{
    purr_writer *w = &purr_managed_recorded_bytes;
    if (!w->size) return purr_managed_give(NULL, 0);
    const uint32_t size = purr_managed_give(w->data, w->size);
    *w = (purr_writer){.grows = true};
    return size;
}

// Which recording the bytes are of, from 1 (0: none): it goes up where the
// match begins again from a checkpoint (purr_managed_restore), whose ticks
// are a recording of their own, from the checkpoint's world. The host asks
// after taking bytes, and keeps each number's apart. What it hadn't taken of
// the one before is gone: it takes them before it restores.
PURR_MANAGED_EXPORT(purr_managed_recording_part) uint32_t purr_managed_recording_part(void)
{
    return purr_managed_recorded_part;
}

// The match is over for the host (it ended, or the host stops it): the
// recording's end is written, to take with what's left, which says it was
// closed rather than cut short. Nothing is recorded after it. 1, or 0 where
// nothing was being recorded.
PURR_MANAGED_EXPORT(purr_managed_recording_end) uint32_t purr_managed_recording_end(void)
{
    if (!purr_managed_records || !purr_managed_recorded_part || purr_managed_recorded_ended) return 0;
    purr_recording_write_end(&purr_managed_recorded_bytes);
    if (purr_managed_recorded_bytes.overflow) purr_out_of_memory();
    purr_managed_recorded_ended = true;
    return 1;
}

static struct {
    uint32_t peer, size;
    uint8_t data[PURR_NET_MTU];
} purr_managed_packets[64];
static uint32_t purr_managed_first, purr_managed_count;

static void purr_managed_transport_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)self;
    if (to.kind == PURR_ADDRESS_NETWORK && to.host && size <= PURR_NET_MTU)
        purr_managed_send(to.host, data, size);
}
static uint32_t purr_managed_transport_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    (void)self;
    if (!purr_managed_count) return 0;
    const uint32_t at = purr_managed_first;
    purr_managed_first = (at + 1u) % 64u;
    purr_managed_count--;
    const uint32_t size = purr_managed_packets[at].size;
    if (size > capacity) return 0;
    *from = (purr_address){.kind = PURR_ADDRESS_NETWORK, .host = purr_managed_packets[at].peer};
    memcpy(data, purr_managed_packets[at].data, size);
    return size;
}
static void purr_managed_transport_close(void *self) { (void)self; }
static void purr_managed_transport_end(void *self) { (void)self; purr_managed_ended = true; }
static double purr_managed_clock(void *self) { (void)self; return purr_managed_now; }

// The calls every host makes. The store's (purr_managed_store and those after it) are more of ABI 1, each version
// of theirs offered by the host: a host older than them runs the module as it ran one without them.
PURR_MANAGED_EXPORT(purr_managed_abi) uint32_t purr_managed_abi(void) { return 1; }
PURR_MANAGED_EXPORT(purr_managed_alloc) void *purr_managed_alloc(const uint32_t size) { return malloc(size); }
PURR_MANAGED_EXPORT(purr_managed_free) void purr_managed_free(void *p) { free(p); }
// The simulation identity in hex, from the game's <name>_identity.c
extern const char purr_game_identity_text[65];
PURR_MANAGED_EXPORT(purr_managed_simulation) const char *purr_managed_simulation(void) { return purr_game_identity_text; }

PURR_MANAGED_EXPORT(purr_managed_init)
uint32_t purr_managed_init(const double now, const uint32_t seed, const uint8_t *parameters,
                          const uint32_t size, const uint8_t *pack, const uint32_t pack_size)
{
    if (purr_managed_server || size > PURR_HOSTING_PARAMETER_BYTES) return 0;
#if defined(PURR_HAS_ASSETS) && PURR_SERVER_HAS_ASSETS
    if (!pack_size || !purr_assets_load(pack, pack_size)) return 0;
#else
    (void)pack; (void)pack_size;
#endif
    purr_hosting_desc host = {.game = &purr_game_api};
    if (purr_server_entry) purr_server_entry(&host);
    // Native process orchestration has no equivalent inside one match sandbox.
    if (host.ready || host.poll || host.authorize || host.secure_peer) {
        fputs("Managed matches use project admission policy and the trusted HTTP API; native authorize/ready/poll hooks are unsupported.\n", stderr);
        return 0;
    }
    if ((purr_managed_write_save != NULL) != (purr_managed_read_save != NULL)) {
        fputs("Define both purr_managed_write_save and purr_managed_read_save, or neither.\n", stderr); return 0;
    }
#ifdef PURR_MAIN_IS_LOCAL
    if (!host.start) {
        fputs("Main is local; define purr_server_entry and select a match scene in its start callback.\n", stderr); return 0;
    }
#endif
    purr_server_desc *d = &purr_managed_description;
    *d = (purr_server_desc){.seed = seed};
    const purr_hosting_request request = {.parameters = parameters, .parameter_size = size};
    if (host.start && !host.start(host.user, &request, d)) return 0;
    d->game = &purr_game_api;
    d->jobs = NULL;
    d->entropy = purr_managed_entropy;
    // The host's store, where it keeps one, in place of any the start named (an io, or a store of the game's C)
    if (purr_managed_keeps) d->store = purr_managed_store_of();
    d->transports[0] = (purr_transport){0};
    d->transports[1] = (purr_transport){.send = purr_managed_transport_send, .receive = purr_managed_transport_receive,
        .close = purr_managed_transport_close, .end = purr_managed_transport_end,
        .clock = purr_managed_clock, .arrived = purr_managed_clock};
    if (purr_managed_records) { // In place of any journal the start named: the host's recording is the match's
        d->journal = purr_managed_recorded_tick;
        d->journal_user = NULL;
    }
    purr_managed_now = now;
    purr_managed_server = purr_server_create(d, now);
    d->start = NULL; // The callback's start value need not survive creation.
    if (purr_managed_server) purr_managed_store_began();
    purr_managed_recorded_began(d->tick_rate);
    return purr_managed_server != NULL;
}

PURR_MANAGED_EXPORT(purr_managed_receive)
void purr_managed_receive(const uint32_t peer, const uint8_t *data, const uint32_t size, const double now)
{
    (void)now;
    if (!peer || !size || size > PURR_NET_MTU || purr_managed_count == 64) return;
    const uint32_t at = (purr_managed_first + purr_managed_count++) % 64u;
    purr_managed_packets[at].peer = peer;
    purr_managed_packets[at].size = size;
    memcpy(purr_managed_packets[at].data, data, size);
}
PURR_MANAGED_EXPORT(purr_managed_update) void purr_managed_update(const double now)
{
    purr_managed_now = now;
    if (purr_managed_server) purr_server_update(purr_managed_server, now);
}
PURR_MANAGED_EXPORT(purr_managed_status) uint32_t purr_managed_status(void)
{
    return purr_managed_server ? purr_server_player_count(purr_managed_server)
        | (purr_managed_ended || (purr_game_api.ended && purr_game_api.ended(purr_server_world(purr_managed_server)))
                || (purr_game_api.endless && purr_game_api.endless(false))
            ? UINT32_C(0x40000000) : 0u) : 0u;
}

// Versioned envelope belongs to this exact WASM release. Authentication and
// player-cookie metadata remain outside the game's serialized world/payload.
typedef struct purr_managed_checkpoint {
    uint32_t magic, size;
    purr_player_set players, leaving;
    uint64_t digests[PURR_GAME_PLAYERS];
    uint8_t identities[PURR_GAME_PLAYERS][32];
    purr_player_set banned; // Session.Ban and purr_server_ban: kept out for the rest of the match
    purr_player_set replaced; // Numbers given to somebody else, whose join hasn't run
    char ban_messages[PURR_GAME_PLAYERS][PURR_MESSAGE_BYTES];
    uint32_t tick_rate, seed;
    float dt;
    bool closed, started;
} purr_managed_checkpoint;

PURR_MANAGED_EXPORT(purr_managed_save)
uint32_t purr_managed_save(uint8_t *out, const uint32_t capacity)
{
    if (!purr_managed_server) return 0;
    const void *world = purr_server_world(purr_managed_server);
    uint32_t (*write)(const void *, uint8_t *, uint32_t) = purr_managed_write_save
        ? purr_managed_write_save : purr_game_api.pack_world;
    const uint32_t size = write(world, NULL, 0);
    if (!size || size > UINT32_MAX - sizeof(purr_managed_checkpoint)) return 0;
    const uint32_t total = size + (uint32_t)sizeof(purr_managed_checkpoint);
    if (!out || capacity < total) return total;
    purr_managed_checkpoint *checkpoint = calloc(1, sizeof *checkpoint);
    if (!checkpoint) return 0;
    checkpoint->magic = UINT32_C(0x344d4454);
    checkpoint->size = size;
    purr_server_recovery recovery = {.digests = checkpoint->digests, .identities = checkpoint->identities,
                                     .ban_messages = checkpoint->ban_messages};
    purr_server_recovery_state(purr_managed_server, &recovery);
    checkpoint->players = recovery.players;
    checkpoint->banned = recovery.banned;
    checkpoint->replaced = recovery.replaced;
    checkpoint->leaving = recovery.leaving;
    checkpoint->tick_rate = recovery.tick_rate;
    checkpoint->seed = recovery.seed;
    checkpoint->dt = recovery.dt;
    checkpoint->closed = recovery.closed;
    checkpoint->started = recovery.started;
    memcpy(out, checkpoint, sizeof *checkpoint);
    free(checkpoint);
    return write(world, out + sizeof(purr_managed_checkpoint), size) == size ? total : 0;
}

PURR_MANAGED_EXPORT(purr_managed_restore)
uint32_t purr_managed_restore(const uint8_t *data, const uint32_t size, const double now)
{
    if (!purr_managed_server || size < sizeof(purr_managed_checkpoint)) return 0;
    purr_managed_checkpoint *checkpoint = malloc(sizeof *checkpoint);
    if (!checkpoint) return 0;
    memcpy(checkpoint, data, sizeof *checkpoint);
    if (checkpoint->magic != UINT32_C(0x344d4454) || checkpoint->size != size - sizeof *checkpoint
        || !checkpoint->tick_rate || checkpoint->tick_rate > 1000
        || !(checkpoint->dt > 0.0f && checkpoint->dt <= 1.0f)
        || checkpoint->players.words > PURR_PLAYER_SET_BITS / 64u
        || checkpoint->leaving.words > PURR_PLAYER_SET_BITS / 64u
        || checkpoint->banned.words > PURR_PLAYER_SET_BITS / 64u
        || checkpoint->replaced.words > PURR_PLAYER_SET_BITS / 64u) { free(checkpoint); return 0; }
    void *world = calloc(1, purr_game_api.world_size);
    if (!world) { free(checkpoint); return 0; }
    bool (*read)(void *, const uint8_t *, uint32_t) = purr_managed_read_save
        ? purr_managed_read_save : purr_game_api.unpack_world;
    const bool loaded = read(world, data + sizeof *checkpoint, checkpoint->size);
    purr_server *restored = NULL;
    if (loaded) {
        purr_server_desc d = purr_managed_description;
        d.world = world;
        d.players = checkpoint->players;
        d.leaving = checkpoint->leaving;
        d.digests = checkpoint->digests;
        d.identities = (const uint8_t (*)[32])checkpoint->identities;
        d.banned = checkpoint->banned;
        d.replaced = checkpoint->replaced;
        d.ban_messages = (const char (*)[PURR_MESSAGE_BYTES])checkpoint->ban_messages;
        d.closed = checkpoint->closed;
        d.tick_rate = checkpoint->tick_rate;
        d.seed = checkpoint->seed;
        d.wait_for_first = !checkpoint->started;
        d.dt = checkpoint->dt;
        purr_managed_now = now;
        // Its waiting tasks ask the store again (purr_game.stored_again), with its first tick's requests
        restored = purr_server_create(&d, now);
    }
    const uint32_t restored_rate = checkpoint->tick_rate;
    free(checkpoint);
    if (purr_game_api.free_world) purr_game_api.free_world(world);
    free(world);
    if (!restored) return 0;
    purr_managed_store_began();
    // What the server it replaces asked and never handed over (its start's, before the checkpoint's world took its
    // place) is nobody's: its start's saves would be written over what the match kept
    purr_managed_dropping = true;
    purr_server_destroy(purr_managed_server);
    purr_managed_dropping = false;
    purr_managed_server = restored;
    purr_managed_first = purr_managed_count = 0;
    purr_managed_ended = false;
    purr_managed_recorded_began(restored_rate); // Another recording, from the checkpoint's world
    return 1;
}

#ifdef PURR_GAME_SHARDED
// ---------------------------------------------------------------------------
// Shards: an instance of a sharded game runs one shard
// of a world, a match like any (its update, receive, status, save and restore
// are the ones above), with its agent (purr/shard_agent.h); or the world's
// coordinator (purr/shard_coordinator.h). The service carries their reports
// and instructions between them. Bytes they give the host are in
// purr_managed_bytes() until the next call that gives any.
#include "purr/shard_agent.h"
#include "purr/shard_coordinator.h"

// The shard's journal (purr_server_desc.journal): each tick's record, which
// the host keeps before anything the shard reports goes on.
PURR_MANAGED_IMPORT(journal) extern void purr_managed_journal(uint32_t tick, const void *data, uint32_t size);

static purr_shard_agent *purr_managed_agent;
static uint32_t purr_managed_ticks_before; // Its ticks before this server's first, which its journal numbers on from
static void *purr_managed_staged;          // A world being made from a checkpoint and its records
static uint32_t purr_managed_staged_next;
static purr_shard_coordinator *purr_managed_coordinator;

static void purr_managed_record(void *user, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    (void)user;
    const uint32_t on = purr_managed_ticks_before + tick;
    if (!purr_managed_ticks_before || size < 4u) {
        purr_managed_journal(on, record, size);
        return;
    }
    uint8_t *numbered = malloc(size);
    if (!numbered) purr_out_of_memory();
    memcpy(numbered, record, size);
    for (uint32_t k = 0; k < 4u; k++) numbered[k] = (uint8_t)(on >> (8u * k));
    purr_managed_journal(on, numbered, size);
    free(numbered);
}

static bool purr_managed_shard_assets(const uint8_t *pack, const uint32_t pack_size)
{
#if defined(PURR_HAS_ASSETS) && PURR_SERVER_HAS_ASSETS
    return pack_size && purr_assets_load(pack, pack_size);
#else
    (void)pack;
    (void)pack_size;
    return true;
#endif
}

// A shard's server from `world`, and its agent
static uint32_t purr_managed_shard_serve(const double now, const uint32_t seed, const uint32_t shard, const void *world,
                                         const bool fresh, purr_storage *asked)
{
    purr_server_desc *d = &purr_managed_description;
    *d = (purr_server_desc){.seed = seed};
    d->game = &purr_game_api;
    d->world = world;
    d->closed = shard != PURR_SHARD_ROOT; // Players join the world at the root, and a region takes those it's told of
    d->entropy = purr_managed_entropy;
    d->store = purr_managed_store_of(); // Every shard of the world keeps the one store the host has for it
    d->asked = asked;
    d->transports[1] = (purr_transport){.send = purr_managed_transport_send, .receive = purr_managed_transport_receive,
        .close = purr_managed_transport_close, .end = purr_managed_transport_end,
        .clock = purr_managed_clock, .arrived = purr_managed_clock};
    d->journal = purr_managed_record;
    purr_managed_now = now;
    purr_managed_server = purr_server_create(d, now);
    d->world = NULL;
    d->asked = NULL;
    if (!purr_managed_server) return 0;
    purr_managed_store_began();
    purr_managed_agent = purr_shard_agent_create(&purr_game_api, purr_managed_server, shard, purr_managed_ticks_before, fresh);
    return purr_managed_agent != NULL;
}

// A shard started anew from its CONFIG message, at the world's tick
PURR_MANAGED_EXPORT(purr_managed_shard_new)
uint32_t purr_managed_shard_new(const double now, const uint32_t seed, const uint32_t shard, const uint32_t tick,
                                const uint8_t *config, const uint32_t config_size, const uint8_t *pack, const uint32_t pack_size)
{
    if (purr_managed_server || purr_managed_coordinator || !purr_managed_shard_assets(pack, pack_size)) return 0;
    purr_hosting_desc host = {.game = &purr_game_api};
    if (purr_server_entry) purr_server_entry(&host);
    purr_server_desc chosen = {.seed = seed};
    const purr_hosting_request request = {0};
    if (shard == PURR_SHARD_ROOT && host.start && !host.start(host.user, &request, &chosen)) return 0;
    void *world = calloc(1, purr_game_api.world_size);
    if (!world) return 0;
    const float dt = 1.0f / (float)(purr_game_api.tick_rate ? purr_game_api.tick_rate : 60u);
    // What the start asks of the store (its EarlySpawned handlers' saves and loads) is the server's first tick's to hand over
    purr_storage asked = {0};
    if (purr_game_api.stored) purr_storage_bind(world, &asked);
    purr_game_api.shards->start(world, dt, shard == PURR_SHARD_ROOT ? chosen.start : NULL, seed, tick, config, config_size);
    if (purr_game_api.stored) purr_storage_unbind(world);
    purr_managed_ticks_before = 0;
    const uint32_t made = purr_managed_shard_serve(now, seed, shard, world, false, &asked);
    purr_storage_free(&asked);
    if (purr_game_api.free_world) purr_game_api.free_world(world);
    free(world);
    return made;
}

// A shard from a checkpoint: its world (purr_managed_shard_stage), then each
// journal record kept since (purr_managed_shard_replay), then it serves
// (purr_managed_shard_begin)
PURR_MANAGED_EXPORT(purr_managed_shard_stage)
uint32_t purr_managed_shard_stage(const uint8_t *world, const uint32_t size, const uint32_t tick, const uint8_t *pack,
                                  const uint32_t pack_size)
{
    if (purr_managed_server || purr_managed_staged || !purr_managed_shard_assets(pack, pack_size)) return 0;
    purr_managed_staged = calloc(1, purr_game_api.world_size);
    if (!purr_managed_staged) return 0;
    if (!purr_game_api.unpack_world(purr_managed_staged, world, size)) {
        if (purr_game_api.free_world) purr_game_api.free_world(purr_managed_staged);
        free(purr_managed_staged);
        purr_managed_staged = NULL;
        return 0;
    }
    purr_managed_staged_next = tick;
    return 1;
}

PURR_MANAGED_EXPORT(purr_managed_shard_replay)
uint32_t purr_managed_shard_replay(const uint8_t *record, const uint32_t size)
{
    uint32_t tick;
    if (!purr_managed_staged || !purr_replay_tick(record, size, &tick)) return 0;
    if (tick < purr_managed_staged_next) return 1; // From before the checkpoint
    if (tick != purr_managed_staged_next || !purr_replay(&purr_game_api, purr_managed_staged, record, size, NULL)) return 0;
    purr_managed_staged_next++;
    return 1;
}

PURR_MANAGED_EXPORT(purr_managed_shard_begin)
uint32_t purr_managed_shard_begin(const double now, const uint32_t seed, const uint32_t shard)
{
    if (!purr_managed_staged) return 0;
    purr_managed_ticks_before = purr_managed_staged_next;
    const uint32_t made = purr_managed_shard_serve(now, seed, shard, purr_managed_staged, true, NULL);
    if (purr_game_api.free_world) purr_game_api.free_world(purr_managed_staged);
    free(purr_managed_staged);
    purr_managed_staged = NULL;
    return made;
}

// How busy the shard is, as its host measures it (purr_shard_agent_busy):
// the share of the time its updates take of late
PURR_MANAGED_EXPORT(purr_managed_shard_busy) void purr_managed_shard_busy(const float busy)
{
    purr_shard_agent_busy(purr_managed_agent, busy);
}

// Its report, after an update: its size, the bytes in purr_managed_bytes()
PURR_MANAGED_EXPORT(purr_managed_shard_report) uint32_t purr_managed_shard_report(void)
{
    uint32_t size = 0;
    return purr_managed_agent ? purr_managed_give(purr_shard_agent_report(purr_managed_agent, &size), size) : 0u;
}

PURR_MANAGED_EXPORT(purr_managed_shard_apply)
uint32_t purr_managed_shard_apply(const uint8_t *data, const uint32_t size)
{
    return purr_managed_agent && purr_shard_agent_apply(purr_managed_agent, data, size);
}

// The coordinator, from its description: 48 bytes the world's box, 3 u32 its
// split, u32 most entities, u8 whether it makes checkpoints, f64 every how
// many seconds, f32 the busiest a shard should be
static bool purr_managed_coordinator_desc(const uint8_t *data, const uint32_t size, purr_shard_coordinator_desc *out)
{
    purr_reader r = {data, size, 0, false};
    const uint8_t *lo = purr_read_bytes(&r, 24u), *hi = purr_read_bytes(&r, 24u);
    if (!lo || !hi || !purr_game_api.shards) return false;
    *out = (purr_shard_coordinator_desc){.players = purr_game_players(&purr_game_api), .range = purr_game_api.shards->range,
                                         .dims = purr_game_api.shards->dims, .layout = purr_game_api.hash};
    // Its checkpoints say this build made them, and only this build's are loaded (purr_shard_checkpoint_id)
    memcpy(out->simulation, purr_game_api.simulation, sizeof out->simulation);
    memcpy(out->world.lo, lo, 24u);
    memcpy(out->world.hi, hi, 24u);
    for (uint32_t k = 0; k < 3u; k++) out->split[k] = purr_read_u32(&r);
    out->most_entities = purr_read_u32(&r);
    out->checkpoints = purr_read_u8(&r) != 0;
    const uint64_t seconds = purr_read_u64(&r);
    memcpy(&out->checkpoint_seconds, &seconds, sizeof seconds);
    const uint32_t busiest = purr_read_u32(&r);
    memcpy(&out->busiest, &busiest, sizeof busiest);
    return !r.failed && r.at == r.size;
}

PURR_MANAGED_EXPORT(purr_managed_coordinator_create)
uint32_t purr_managed_coordinator_create(const double now, const uint8_t *desc, const uint32_t size)
{
    purr_shard_coordinator_desc d;
    if (purr_managed_server || purr_managed_coordinator || !purr_managed_coordinator_desc(desc, size, &d)) return 0;
    d.world_id[0] = purr_managed_entropy(); // The world's own name, in each of its checkpoints
    d.world_id[1] = purr_managed_entropy();
    purr_managed_coordinator = purr_shard_coordinator_create(&d, now);
    return purr_managed_coordinator != NULL;
}

PURR_MANAGED_EXPORT(purr_managed_coordinator_load)
uint32_t purr_managed_coordinator_load(const double now, const uint8_t *desc, const uint32_t desc_size, const uint8_t *data,
                                       const uint32_t size)
{
    purr_shard_coordinator_desc d;
    if (purr_managed_server || purr_managed_coordinator || !purr_managed_coordinator_desc(desc, desc_size, &d)) return 0;
    purr_managed_coordinator = purr_shard_coordinator_load(&d, data, size, now);
    return purr_managed_coordinator != NULL;
}

PURR_MANAGED_EXPORT(purr_managed_coordinator_report)
uint32_t purr_managed_coordinator_report(const uint8_t *report, const uint32_t size)
{
    return purr_shard_coordinator_report(purr_managed_coordinator, report, size);
}

PURR_MANAGED_EXPORT(purr_managed_coordinator_step) void purr_managed_coordinator_step(const double now)
{
    purr_shard_coordinator_step(purr_managed_coordinator, now);
}

// Its actions since the last step, as bytes: u32 count, then each u8 kind
// (purr_shard_action_kind), u32 shard, u32 tick, and u32 size and bytes of its
// config, its world and its data
PURR_MANAGED_EXPORT(purr_managed_coordinator_actions) uint32_t purr_managed_coordinator_actions(void)
{
    const purr_shard_action *actions;
    const uint32_t count = purr_shard_coordinator_actions(purr_managed_coordinator, &actions);
    purr_writer w = {.grows = true};
    purr_write_u32(&w, count);
    for (uint32_t i = 0; i < count; i++) {
        purr_write_u8(&w, (uint8_t)actions[i].kind);
        purr_write_u32(&w, actions[i].shard);
        purr_write_u32(&w, actions[i].tick);
        purr_write_u32(&w, actions[i].config_size);
        purr_write_bytes(&w, actions[i].config, actions[i].config_size);
        purr_write_u32(&w, actions[i].world_size);
        purr_write_bytes(&w, actions[i].world, actions[i].world_size);
        purr_write_u32(&w, actions[i].size);
        purr_write_bytes(&w, actions[i].data, actions[i].size);
    }
    if (w.overflow) purr_out_of_memory();
    return purr_managed_give(w.data, w.size);
}

PURR_MANAGED_EXPORT(purr_managed_coordinator_instructions)
uint32_t purr_managed_coordinator_instructions(const uint32_t shard)
{
    uint32_t size = 0;
    return purr_managed_give(purr_shard_coordinator_instructions(purr_managed_coordinator, shard, &size), size);
}

PURR_MANAGED_EXPORT(purr_managed_coordinator_kept) void purr_managed_coordinator_kept(void)
{
    purr_shard_coordinator_kept(purr_managed_coordinator);
}

PURR_MANAGED_EXPORT(purr_managed_coordinator_restarted) void purr_managed_coordinator_restarted(const uint32_t shard)
{
    purr_shard_coordinator_restarted(purr_managed_coordinator, shard);
}

// Each shard's tick in a checkpoint, from which its journal's records are
// still needed: u32 count, then each u32 shard and u32 tick
PURR_MANAGED_EXPORT(purr_managed_checkpoint_ticks)
uint32_t purr_managed_checkpoint_ticks(const uint8_t *data, const uint32_t size, const uint32_t shards)
{
    purr_writer w = {.grows = true};
    const uint32_t at = w.size;
    purr_write_u32(&w, 0u);
    uint32_t count = 0;
    for (uint32_t shard = 0; shard < shards; shard++) {
        const uint8_t *world = NULL;
        uint32_t world_size = 0, tick = 0;
        if (!purr_shard_checkpoint_world(data, size, shard, &world, &world_size, &tick)) continue;
        purr_write_u32(&w, shard);
        purr_write_u32(&w, tick);
        count++;
    }
    if (w.overflow) purr_out_of_memory();
    purr_shard_patch_u32(w.data + at, count);
    return purr_managed_give(w.data, w.size);
}

// One shard's world in a checkpoint, to start it again elsewhere: u32 the tick
// its journal goes on from, then its world; 0 for none
PURR_MANAGED_EXPORT(purr_managed_checkpoint_world)
uint32_t purr_managed_checkpoint_world(const uint8_t *data, const uint32_t size, const uint32_t shard)
{
    const uint8_t *world = NULL;
    uint32_t world_size = 0, tick = 0;
    // Another build's checkpoint has no world for this one: a shard isn't staged from it
    if (purr_shard_checkpoint_fits(data, size, purr_game_api.simulation, purr_game_api.hash) != PURR_SHARD_CHECKPOINT_FITS
        || !purr_shard_checkpoint_world(data, size, shard, &world, &world_size, &tick)) return purr_managed_give(NULL, 0);
    purr_writer w = {.grows = true};
    purr_write_u32(&w, tick);
    purr_write_bytes(&w, world, world_size);
    if (w.overflow) purr_out_of_memory();
    return purr_managed_give(w.data, w.size);
}

PURR_MANAGED_EXPORT(purr_managed_coordinator_checkpointing) uint32_t purr_managed_coordinator_checkpointing(void)
{
    return purr_shard_coordinator_checkpointing(purr_managed_coordinator);
}

PURR_MANAGED_EXPORT(purr_managed_coordinator_count) uint32_t purr_managed_coordinator_count(void)
{
    return purr_shard_coordinator_count(purr_managed_coordinator);
}

// The match its host knows a shard by, below 2^48, as a double
PURR_MANAGED_EXPORT(purr_managed_coordinator_set_match)
void purr_managed_coordinator_set_match(const uint32_t shard, const double match)
{
    if (match >= 0.0 && match < 281474976710656.0)
        purr_shard_coordinator_set_match(purr_managed_coordinator, shard, (uint64_t)match);
}
#endif
