#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/entity.h"
#include "purr/list.h"
#include "purr/net.h"
#include "purr/page.h"
#include "purr/player.h"

// Shards: one match world split across servers by where things are
//
// Each shard is an ordinary match world, which the generated game makes a
// shard by its hidden shard state. Everything a shard hears from another, or
// from the orchestrator, is a message the server hands it for a tick
// (purr_server_inject): its clients get it in that tick's frame and apply it
// the same way, so they keep the server's world. What a shard has to say goes
// in its outbox, which is world state: the orchestrator reads it after each
// tick, delivers each message, and acknowledges it, and the shard lets it go.
//
// Messages that change who owns something are numbered by their sender, and
// a receiver applies each number once, in order: a shard restored from a
// checkpoint sends again what it hadn't heard acknowledged, and receivers drop
// what they already applied. Ghosts (copies of other shards' entities near the
// border) are state, the newest of which wins, so they're not numbered.

// Who a message is from when it's from the orchestrator, not a shard.
#define PURR_SHARD_ORCHESTRATOR 0xFFFFFFFFu
// The root shard: the singletons, what has no position, and the code that runs
// for no entity.
#define PURR_SHARD_ROOT 0u
// A world that's no shard: an ordinary match of a sharded game, which owns all
// it holds.
#define PURR_SHARD_NONE (-1)

// Message kinds: a message is its kind (one byte), its sender (u32), its number
// (u32, 0 for messages that aren't numbered), then what the kind says.
typedef enum purr_shard_kind {
    // Orchestrator: u32 shard id, u8 role, u64 public identity clock, then
    // regions (u32 count, each u32 shard, six doubles and u64 match), then,
    // for a shard that starts after others, u32 count of those that sent
    // messages before it (each u32 shard and u32 the last one's number).
    PURR_SHARD_CONFIG = 1,
    // Orchestrator: the regions, as in CONFIG.
    PURR_SHARD_MAP = 2,
    // A shard's ghosts for this one, since the last it sent: u32 count of
    // trees, each varint 0 and the tree as purr_shard_game.border packs it, or
    // what changed of one this shard holds as a ghost of the sender's: varint 1
    // + the size of its runs, varint64 birth, u64 lineage (its root), u64
    // purr_hash of the tree's bytes as this shard packs its ghost of it (the
    // base), then the runs, each a varint of bytes the same * 8 + bytes changed
    // (7: a varint of how many more than 7 follows it) and those bytes XOR the
    // base's, and what's after the last of them is the same; then u32 count of
    // handles it no longer holds near
    // here (u64 birth, u64 lineage each), then u8 whether the singletons
    // follow, and if so, them. A base that isn't what the sender sent is asked
    // for whole (STALE).
    PURR_SHARD_GHOSTS = 4,
    // Numbered: an entity moving here, u8 flags (PURR_SHARD_BORROWED), u32 the
    // shard it's borrowed from, u32 the tick it runs next (Time.tick: a server
    // that isn't there yet keeps it, and what its sender sent after it, until
    // it is), then the entity as border packs it, its tasks,
    // and in a game that tells shards of events (TOLD) the messages it had
    // heard: varint count, each a varint shard, the last one taken of it, and
    // the last one of a TOLD still kept.
    PURR_SHARD_ARRIVE = 5,
    // Numbered: a shard asks for an entity: u32 the shard asking, then the
    // entity (u64 birth, u64 lineage). The one that owns it lends it, and
    // one that doesn't hands the request on to the one that does.
    PURR_SHARD_BORROW = 6,
    // Numbered: the entity a shard asked for is gone (u64 birth, u64 lineage).
    PURR_SHARD_GONE = 7,
    // Numbered: an event for an entity this shard owns: u64 birth, u64
    // lineage, u32 the event's number, u32 its sender (a command's), u64 its
    // cause, then its value.
    PURR_SHARD_EVENT = 8,
    // Numbered: a scene unloaded: its entities here go too (u64 birth, u64 lineage).
    PURR_SHARD_UNLOAD = 9,
    // Orchestrator: everything this shard sent, numbered up to and including
    // this (u32), has been delivered.
    PURR_SHARD_ACK = 10,
    // Orchestrator: a player joined (u8 1) or left (u8 0) the world: u32 PlayerID.
    PURR_SHARD_PLAYER = 11,
    // Numbered: a singleton moving here (u32 its number, u32 the shard it's
    // borrowed from, then its value).
    PURR_SHARD_SINGLETON = 12,
    // Numbered: a shard asks for a singleton (u32 the shard asking, u32 its number).
    PURR_SHARD_BORROW_SINGLETON = 13,
    // Orchestrator: where a player plays: u32 PlayerID, u32 its home shard, u32
    // count, then the shards its machine follows, its home among them, each
    // u32 shard and u64 the match a host knows it by (0 in one process).
    // Count 0: the player's gone. Every shard keeps every player's, so a
    // player's machine reads its own from whichever shard's world it has.
    PURR_SHARD_ROUTE = 14,
    // Orchestrator: this shard's region merged into another shard's (u32 its
    // id): everything it owns goes, by position, and what has no position to
    // that shard, after which it ends.
    PURR_SHARD_RETIRE = 15,
    // Numbered: an entity died (u64 birth, u64 lineage). The coordinator
    // removes its owner entry and releases retained AWAY metadata elsewhere.
    PURR_SHARD_FREED = 16,
    // Numbered, to the root: a region's code wrote the root's fields of the
    // singletons holding a C library's state ([Native]): their bytes, as GHOSTS
    // carries the root's. The root takes them, and every shard has them then.
    PURR_SHARD_SHARED = 17,
    // Numbered, to a shard whose GHOSTS changed a tree this shard holds no
    // base for (u32 index, u32 generation, its root): its next has it whole.
    // The sender's agent reads it as it's handed; the world does nothing.
    PURR_SHARD_STALE = 18,
    // Numbered, to every shard: an event with [Each] handlers was sent to the
    // match (a player joined): u32 which event, u64 its cause, u32 the tick it
    // was sent in, u32 which of those the sender told that every machine's
    // local handlers hear it is (0: they don't), then its value. The shard it
    // was sent on ran its handlers of no entity, and each shard runs its
    // [Each] handlers for the entities it owns: each entity once, as it takes
    // with it, when it moves, what its shard had been told.
    PURR_SHARD_TOLD = 19,
    // Numbered, to every shard: each has every TOLD of the sender's through
    // this number (u32), and nothing on its way can have missed one: they're
    // let go.
    PURR_SHARD_SETTLED = 20,
    // Numbered, to every shard: the events of a few ticks that were sent to the
    // match and that local handlers alone hear, on every machine: varint which
    // of those the sender told the first is, varint the tick that was sent in,
    // then varints: 0, the next tick; 1, one that went by itself, as a TOLD;
    // else 2 + which event, its value after it. However many are sent, the
    // messages the match is played by don't wait behind them: a shard sends one
    // of these every few ticks, and no more than PURR_SHARD_HEARD_BYTES lets it.
    // An event past that is heard by the machines that follow the shard alone.
    PURR_SHARD_HEARD = 21,
} purr_shard_kind;

// What the shards tell each other in PURR_SHARD_HEARD, at most: bytes a tick, of
// all the regions together, each having its part, and as much of the root. The
// second is for the kinds of event the first has no room left for, each having
// its part of it: one that's sent now and then isn't lost among the thousands of
// another. Either may be that of so many ticks at once, which one tick's
// frame has room for.
#define PURR_SHARD_HEARD_BYTES 384
#define PURR_SHARD_HEARD_SPARE 128
#define PURR_SHARD_HEARD_BURST 24
// Ticks between two of a region's, at least: more in a world of many regions,
// up to the second, so together they're a few of the PURR_SHARD_MESSAGES_PER_TICK
#define PURR_SHARD_HEARD_EVERY 4
#define PURR_SHARD_HEARD_SELDOM 32
// Ticks for which a region's own machines hear these too, after another came:
// that one never ran the ticks the first of them was sent in
#define PURR_SHARD_HEARD_CAME 64

// Which event another shard told of a shard's local handlers hear (purr_heard.same):
// the shard that told it (20 bits), the tick it was sent in (its low 16) and
// which of those that shard told it is (its low 28).
static inline uint64_t purr_shard_told_id(const uint32_t from, const uint32_t tick, const uint32_t number)
{
    return (uint64_t)from << 44 | (uint64_t)(tick & 0xFFFFu) << 28 | (number & 0xFFFFFFFu);
}

// A shard a player's machine follows, and the match its host knows it by.
typedef struct purr_shard_link {
    uint32_t shard;
    uint64_t match;
} purr_shard_link;

// ARRIVE's flags
#define PURR_SHARD_BORROWED 1u
// ...and where the tick and the entity are in its bytes
#define PURR_SHARD_ARRIVE_TICK 14u
#define PURR_SHARD_ARRIVE_TREE 18u

typedef enum purr_shard_role {
    PURR_SHARD_REGION = 0,
    PURR_SHARD_ROOT_ROLE = 1,
} purr_shard_role;

// Where an outbox message goes (purr_shard_outgoing.route).
typedef enum purr_shard_route {
    PURR_SHARD_TO_SHARD = 0,  // to `target`, a shard's id
    PURR_SHARD_TO_OWNER = 1,  // to whichever shard owns `entity` now
    PURR_SHARD_TO_ALL = 2,    // to every shard but the sender
    PURR_SHARD_TO_ORCHESTRATOR = 3,
    PURR_SHARD_TO_RELEASE = 4, // Removes the dead key's directory and retained AWAY metadata
} purr_shard_route;

// A region: the box of positions a shard owns, from lo up to (not including)
// hi. A game partitioned in 2D ignores z.
typedef struct purr_shard_box {
    double lo[3];
    double hi[3];
} purr_shard_box;

// A region, the shard that owns it, and the match its host knows that shard by
// (0 in one process, and until the host says).
typedef struct purr_shard_region {
    uint32_t shard;
    purr_shard_box box;
    uint64_t match;
} purr_shard_region;

// A message in a shard's outbox, as the orchestrator reads it.
typedef struct purr_shard_outgoing {
    uint32_t route;    // purr_shard_route
    uint32_t target;   // TO_SHARD's shard
    purr_entity entity; // TO_OWNER's entity
    uint32_t number;   // The message's own number (its header's)
    const uint8_t *data; // The message, header first, in the outbox's bytes
    uint32_t size;
} purr_shard_outgoing;

// The next message of an outbox's bytes (purr_shard_game.outbox), from `r`:
// false at the end, or where the bytes aren't one.
bool purr_shard_next_outgoing(purr_reader *r, purr_shard_outgoing *out);

// What a confirmed tick kept of a prediction's messages, plus handovers checked against its rows.
bool purr_shard_same_outbox(purr_reader predicted, purr_reader confirmed, uint32_t sent, uint32_t through, uint32_t acked);

// What a shard holds for one player: how many of the entities it owns are the
// player's (Owner), and the box around their positions.
typedef struct purr_shard_presence {
    purr_player_id player;
    uint32_t count;
    purr_shard_box box;
} purr_shard_presence;

// One packed entity, for purr_shard_game.border.
typedef void (*purr_shard_each)(void *context, purr_entity e, const uint8_t *data, uint32_t size);

// The shard state's numbers, for tests and tools.
typedef struct purr_shard_status {
    int32_t id;          // PURR_SHARD_NONE for a world that's no shard
    uint32_t role;       // purr_shard_role
    uint32_t owned;      // Entities it owns
    uint32_t ghosts;     // Copies of other shards' entities it holds
    uint32_t waiting;    // Handlers and commands waiting for a border
    uint32_t outbox;     // Messages not yet acknowledged
    uint32_t lent;       // Requests for what it owns, waiting until it can lend it, and a retiring shard's borrowed singletons
    uint64_t identity_clock; // Public logical birth clock of this endpoint
} purr_shard_status;

// What a sharded game gives the runtime: purr_game.shards, generated for
// games with `settings { shards = true; }`, NULL for others.
typedef struct purr_shard_game {
    double range;  // The game's reach
    uint32_t dims; // 2 or 3: the [Partition] field's
    // Starts `world` as a shard: the root as purr_game.start would (`start`,
    // the scene, or NULL for Main), a region with nothing in it. `config` is a
    // CONFIG message; the world's tick starts at `tick`.
    void (*start)(void *world, float dt, const void *start, uint32_t seed, uint32_t tick, const uint8_t *config,
                  uint32_t config_size);
    // A message for the coming tick, applied to the world before it: the
    // server calls it as it runs the tick, and clients as they apply its frame.
    // False when the bytes aren't a message, which changes nothing.
    bool (*receive)(void *world, const uint8_t *data, uint32_t size);
    // The outbox: every message not yet acknowledged, oldest first, as bytes
    // to free() (NULL for none): each u32 route, u32 target, u32 entity index,
    // u32 entity generation, u32 number, u32 size, then the message itself.
    // purr_shard_next_outgoing reads them.
    uint8_t *(*outbox)(const void *world, uint32_t *size);
    // Each entity the world owns whose position is in `box`, packed as ARRIVE
    // and GHOSTS carry them. Singletons aren't entities: see singletons.
    void (*border)(const void *world, const purr_shard_box *box, purr_shard_each each, void *context);
    // The singletons this world owns, packed as GHOSTS carries them, into
    // bytes to free(); NULL when it owns none.
    uint8_t *(*singletons)(const void *world, uint32_t *size);
    // How many entities it owns, and the owned ones' positions' box.
    uint32_t (*load)(const void *world, purr_shard_box *box);
    // Up to `capacity` positions of owned entities, every `stride`th, for
    // splitting a region by where its entities are.
    uint32_t (*sample)(const void *world, uint32_t stride, double (*out)[3], uint32_t capacity);
    // For each player owning entities here, how many and where (up to
    // `capacity`), and how many there are.
    uint32_t (*presence)(const void *world, purr_shard_presence *out, uint32_t capacity);
    // Its numbers (below), for the orchestrator, tests and tools.
    void (*status)(const void *world, purr_shard_status *out);
    // Each ghost it holds that's the root of what came (a tree comes whole),
    // with the shard whose it is: what a restored orchestrator knows it sent.
    void (*ghosts)(const void *world, void (*each)(void *context, purr_entity e, int32_t source), void *context);
    // A player's route, as the last ROUTE for them said: their home shard,
    // and up to `capacity` of the shards their machine follows. How many it
    // follows, 0 for no route.
    uint32_t (*route)(const void *world, purr_player_id player, uint32_t *home, purr_shard_link *out, uint32_t capacity);
    // The regions as the last CONFIG or MAP said: up to `capacity` of them,
    // and how many there are. Every shard has them, so a player's machine
    // finds the shards owning an area it watches in whichever world it has.
    uint32_t (*regions)(const void *world, purr_shard_region *out, uint32_t capacity);
    // Each entity the shard owns (no ghost), for the orchestrator to know
    // where everything is when it starts from a checkpoint.
    void (*owned)(const void *world, void (*each)(void *context, purr_entity e), void *context);
    // Each other shard whose numbered messages it took, and through which
    // number: what of theirs it has when they send it again.
    void (*taken)(const void *world, void (*each)(void *context, uint32_t shard, uint32_t number), void *context);
    // Through which number it has sent messages of its own.
    uint32_t (*sent)(const void *world);
    // All held ghosts, including children. The coordinator's ghosts() visits only roots.
    void (*held)(const void *world, void (*each)(void *, purr_entity, int32_t), void *context);
    // A held ghost and its owner: -1 when unavailable, 0 if equal, 1 if different. Copy only when 'to' is set.
    int (*pull)(void *to, const void *here, const void *home, purr_entity e, uint32_t source);
    // Compare the predicted endpoint with the hash already computed by the confirmed tick, when predicting all rows.
    uint64_t (*predicted_hash)(const void *world);
    // A handover in a tick with a fixed range: classify just what came across.
    void (*tag_arrivals)(void *world, const void *previous, const void *confirmed, purr_player_id player, purr_player_set *near);
    // Predict the border report from the rows the neighbour is running.
    bool (*pull_border)(void *world, const void *home, uint32_t source, purr_player_id player, purr_player_set *near);
} purr_shard_game;


// Changes across a border that no run of their tick could leave to wait (code
// that can't wait yet), dropped, in this process.
uint64_t purr_shard_dropped(void);
void purr_shard_note_dropped(uint32_t count);

// ---------------------------------------------------------------------------
// What generated code calls (engine/src/shard.c)

// Code that touched what its shard doesn't own: the code (its number in the
// game), the entity it ran for, which of that code's runs this tick it was,
// and what it touched.
// Tagged dependency; singleton indices never occupy Entity identity bits.
// singleton is index + 1, or zero for an entity. Nonapplicable fields are zero.
typedef struct purr_shard_ref {
    purr_entity entity;
    uint64_t singleton;
} purr_shard_ref;
_Static_assert(sizeof(purr_shard_ref) == 24u, "shard references have three explicit words");

static inline purr_shard_ref purr_shard_entity_ref(const purr_entity e)
{
    return (purr_shard_ref){e, 0};
}

static inline purr_shard_ref purr_shard_singleton_ref(const uint32_t index)
{
    return (purr_shard_ref){{0, 0}, (uint64_t)index + 1u};
}

static inline int purr_shard_ref_compare(const purr_shard_ref a, const purr_shard_ref b)
{
    if (a.singleton != b.singleton) return a.singleton < b.singleton ? -1 : 1;
    return purr_entity_compare(a.entity, b.entity);
}

typedef struct purr_shard_attempt {
    uint32_t code;
    uint32_t occurrence;
    purr_entity entity;
    purr_shard_ref touched;
} purr_shard_attempt;

// Two entities a run's code says act on each other now (Shards.Together, +1)
// or no longer (Shards.Apart, -1): its shard keeps them on one shard while
// they do (purr_shard_state.touching).
typedef struct purr_shard_pair {
    purr_entity a, b;
    int32_t delta;
} purr_shard_pair;

// An entity reaching past its position, as a run's code says (Shards.Spans):
// the box it covers, so every shard near any of it has it.
typedef struct purr_shard_span {
    purr_entity e;
    double lo[3], hi[3];
} purr_shard_span;

// A tick's runs: what the last run noted, and what the next skips. Outside the
// world: a tick that ran again starts from the world as it was before it.
typedef struct purr_shard_tick {
    purr_shard_attempt *noted;
    uint32_t noted_count, noted_room;
    purr_shard_attempt *skip; // Sorted by code, entity and occurrence
    uint32_t skip_count, skip_room;
    uint32_t *occurrences;    // Each code's runs so far this run
    uint32_t codes;
    uint32_t runs;            // Runs so far
    bool unknown;             // Code that can't be skipped noted something: no run can avoid it
    purr_shard_pair *pairs;   // What the last run said acts on what, in no order: its shard sorts them
    uint32_t pair_count, pair_room;
    purr_shard_span *spans;   // ...and what it said reaches where
    uint32_t span_count, span_room;
    int lock;
} purr_shard_tick;

// Code that's running now, on this thread: what purr_shard_note records it as.
extern PURR_THREAD_LOCAL uint32_t purr_shard_code;
extern PURR_THREAD_LOCAL uint32_t purr_shard_occurrence;
extern PURR_THREAD_LOCAL purr_entity purr_shard_this;
// Shards.delay: how many ticks the code running now waited on a border
extern PURR_THREAD_LOCAL int32_t purr_shard_delay_now;

// The code running now touched `touched`, which its shard doesn't own: it's
// noted, under a lock, as systems run on several threads.
void purr_shard_note(purr_shard_tick *t, purr_entity touched);
void purr_shard_note_singleton(purr_shard_tick *t, uint32_t singleton);
// Shards.Together(a, b) (delta 1) and Shards.Apart(a, b) (-1), noted the same
// way. NULL: a world that's no shard, where nothing's noted.
void purr_shard_pair_note(purr_shard_tick *t, purr_entity a, purr_entity b, int32_t delta);
// Shards.Spans(e, center, size), noted the same way: e covers that box this tick.
void purr_shard_span_note(purr_shard_tick *t, purr_entity e, double cx, double cy, double cz, double sx, double sy,
                          double sz);
// Whether the next run skips the code running now (purr_shard_code and the rest).
bool purr_shard_skips(const purr_shard_tick *t, uint32_t code, purr_entity entity, uint32_t occurrence);
// What the last run noted, as what the next skips; false when it noted nothing.
bool purr_shard_tick_again(purr_shard_tick *t);
// A new run: nothing noted, every code's count back at 0.
void purr_shard_tick_begin(purr_shard_tick *t, uint32_t codes);
void purr_shard_tick_free(purr_shard_tick *t);
// The entities a skipped run of code touched: up to `capacity` into `out`, and how many.
uint32_t purr_shard_touched(const purr_shard_tick *t, uint32_t code, purr_entity entity, uint32_t occurrence,
                            purr_shard_ref *out, uint32_t capacity);

// Shards.Owns: what the world being ticked or drawn says, which its tick or
// frame tells this thread (purr_shard_use); true with none.
typedef bool (*purr_shard_owner)(const void *world, purr_entity e);
typedef int64_t (*purr_shard_mover)(const void *world);
void purr_shard_use(const void *world, purr_shard_owner owns, purr_shard_mover moves);
bool purr_shard_owns_now(purr_entity e);
// Shards.Of: that world, NULL with none
const void *purr_shard_world_now(void);
// Shards.moves: how many times an entity came to the world being ticked or
// drawn, or left it, as its shard has it; 0 with none.
int64_t purr_shard_moves_now(void);

// A byte list (List<byte>) as one run of bytes: appended to, read whole (to
// purr_shard_bytes_done after), and replaced.
void purr_shard_bytes_append(purr_list *l, const void *data, uint32_t size, uint32_t where);
const uint8_t *purr_shard_bytes_flat(purr_list l, uint32_t *size, bool *copied);
void purr_shard_bytes_done(purr_list l, const uint8_t *flat, bool copied);
void purr_shard_bytes_set(purr_list *l, const void *data, uint32_t size, uint32_t where);

// Writing message headers.
static inline void purr_shard_header(purr_writer *w, const purr_shard_kind kind, const uint32_t from, const uint32_t number)
{
    purr_write_u8(w, (uint8_t)kind);
    purr_write_u32(w, from);
    purr_write_u32(w, number);
}

// A u32 written over four bytes already written, as purr_write_u32 writes one.
static inline void purr_shard_patch_u32(uint8_t *at, const uint32_t value)
{
    for (uint32_t k = 0; k < 4u; k++) at[k] = (uint8_t)(value >> (8u * k));
}

// Whether `p` is in the box: lo <= p < hi on each of `dims` axes.
static inline bool purr_shard_box_holds(const purr_shard_box *b, const double p[3], const uint32_t dims)
{
    for (uint32_t i = 0; i < dims; i++) {
        if (!(p[i] >= b->lo[i] && p[i] < b->hi[i])) return false;
    }
    return true;
}

// Whether two boxes overlap once `a` is grown by `margin` on every side.
static inline bool purr_shard_box_near(const purr_shard_box *a, const purr_shard_box *b, const double margin,
                                       const uint32_t dims)
{
    for (uint32_t i = 0; i < dims; i++) {
        if (a->hi[i] + margin <= b->lo[i] || b->hi[i] <= a->lo[i] - margin) return false;
    }
    return true;
}
