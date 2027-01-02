#pragma once

// What a game's generated C gives purr/embed.h (purrc --embed): each frame's
// view packet, its commands from another program, its scenes by name, and
// what of its types its data layout (purr/layout.h) doesn't say.
//
// The view packet is what views would see this frame, as plain bytes another
// language reads in place: no pointers, nothing the compiler pads, every
// count checkable against its size.
//
//   header, 48 bytes:  u32 magic "TIDV", u32 version, u64 the game's hash
//                      (purr_game.hash), u32 size, u32 flags (1: in a
//                      match), u32 tick, u32 verified tick, f32 alpha,
//                      u32 entities, u32 sections, u32 the entities' stamp
//                      (Kept parts, below; 0: says nothing)
//   entities, 32 bytes each: u64 birth, u64 lineage, u32 flags (1: this
//                      machine's player owns it, 2: a player owns it, 4: a
//                      local entity, this machine's, whose birth and lineage
//                      are its local world's, a namespace of their own),
//                      u32 prefab (UINT32_MAX: none; the game's prefab, by
//                      its number among purr_embed_game.prefabs, a local
//                      entity says where it's the root of one that local
//                      code spawned or loaded: the match's say none yet),
//                      u32 parent (its place
//                      among the entities, UINT32_MAX: a root; a local
//                      entity's is a local entity's), u32 0 (which
//                      entity it is is all in its birth and lineage). The match's entities come
//                      first, then the local entities the other program shows
//                      (purr_packet.shown_local), in a match or not.
//   sections, each from an 8-byte boundary, a 24-byte header first:
//                      u32 kind, u32 type (the layout's type), u32 count,
//                      u32 stride, u32 bytes (after the header), u32 its
//                      stamp (as the entities'; a component's only)
//     COMPONENT, COMPONENT_LOCAL: count u32 rows (places among the
//                      entities), up to 8 bytes, then count values. A
//                      component's section has the local entities' rows of it
//                      after the match's, in its own type and layout (the
//                      layout's local placement of a component, which the
//                      local world keeps, names no section)
//     SINGLETON, SINGLETON_LOCAL: one value (a local singleton's is a
//                      SINGLETON of its own type, in the embed's packet,
//                      outside a match too)
//     STRINGS:         count {u32 offset, u32 length} entries, then the bytes
//                      they're in, each entry's from a multiple of 8 of them,
//                      so it's read in place. A text, list, map, set or grid field of a
//                      value holds an entry's place + 1 here (a map's or set's
//                      in its first word, the rest zero), 0 for empty. Text is
//                      its UTF-8; a list, its elements side by side; a map, u32
//                      count, u32 0, its keys side by side (to 8 bytes), then
//                      its values, in the order they were added; a set, the
//                      same with no values; a grid, 12 i32s {dims, cell bytes,
//                      shift[3], size[3] (0 where open), chunks, 0, 0, 0},
//                      then each chunk: i32 chunk position[3], 0,
//                      then its cells (purr_grid_place's order, to 8 bytes).
//                      Each holds the packet's handles of what it holds in turn.
//                      One that can come to hold itself (the class Node, with
//                      a list of Nodes) is said once in each value: where
//                      it's there again, its field holds the same place with
//                      PURR_PACKET_AGAIN, and in the word after it which of
//                      the value's it is, from 1, as no two packets' places
//                      are to be compared. Without that looked for, it's an
//                      entry the packet hasn't got: one with nothing in it.
//                      An object whose class has its own kind in it with no
//                      list between (Node next) is a list of it alone, and
//                      none is an empty list: the schema's shape of it is a
//                      list whose `count` is 1. A component that has such in
//                      it is one value, all its fields together.
//     EVENTS:          count records, in the order they were heard (stride
//                      0): the match's events this machine heard since the
//                      last packet the other program took (purr_packet_heard),
//                      as its local handlers hear them, each a
//                      40-byte header: u32 size (the record's, a multiple of
//                      8), u32 type (the schema's), u32 flags (1: heard as
//                      predicted, as `local event(Hit hit)` hears it; 2: once
//                      the server confirmed its tick, as `local event(verified
//                      Hit hit)`; 4 beside it: heard again, as the program
//                      asked for what shows its entity to be there first,
//                      purr_embed_hear_again), u32 tick, u64 target birth, u64 target
//                      lineage (zeros: the world), u32 target place (among
//                      the entities, UINT32_MAX: none, or not the same entity
//                      now), u32 0; then its value, its text and lists in
//                      STRINGS.

#include <stdbool.h>
#include <stdint.h>

#include "purr/layout.h"
#include "purr/attached.h"
#include "purr/entity.h"
#include "purr/list.h"
#include "purr/jobs.h"
#include "purr/player_camera.h"
#include "purr/session.h"
#include "purr/table.h"

#define PURR_PACKET_MAGIC 0x56444954u // "TIDV"
#define PURR_PACKET_VERSION 6u
#define PURR_PACKET_HEADER 48u
#define PURR_PACKET_ENTITY 32u
#define PURR_PACKET_SECTION 24u
#define PURR_PACKET_EVENT 40u // An EVENTS record's header
#define PURR_PACKET_EVENT_AGAIN 4u // ...in its flags: the last packet had it too
#define PURR_PACKET_NONE 0xFFFFFFFFu
#define PURR_PACKET_LOCAL_ENTITY 4u // An entity's flag: one of this machine's local world

typedef enum purr_packet_kind {
    PURR_PACKET_COMPONENT = 1,       // Rows (indices into the entities), then their values: the match's, then local entities'
    PURR_PACKET_SINGLETON = 2,       // One value
    PURR_PACKET_COMPONENT_LOCAL = 3, // A match component's local fields: rows, then values
    PURR_PACKET_SINGLETON_LOCAL = 4, // A match singleton's local fields: one value
    PURR_PACKET_STRINGS = 5,         // Text and lists: {offset, length} entries, then their bytes
    PURR_PACKET_EVENTS = 6,          // The match's events this machine heard since the last packet taken: records, each its own size
} purr_packet_kind;

// A packet being written, and what it keeps from frame to frame to write the
// next with: its buffers grow, and stay.
typedef struct purr_packet {
    uint8_t *bytes;
    uint32_t size;
    uint32_t capacity;
    uint32_t sections;
    uint8_t *text; // STRINGS' bytes, and its entries
    uint32_t text_size, text_capacity;
    uint32_t *entries;
    uint32_t entry_count, entry_capacity;
    uint32_t entry_limit; // The entries there's room for: 0 while an entry of a dropped event's is free (purr_packet_heard)
    uint32_t entry_spare; // ...the first such one's place + 1, whose offset is the next one's. 0: none
    struct purr_packet_entity_entry *entity_places;
    uint32_t entity_place_capacity, entity_place_count;
    struct purr_packet_entity_entry *local_places; // ...and the local entities', whose handles are another world's
    uint32_t local_place_capacity, local_place_count;
    // What of the match the other program reads, which is all the packet carries: a bit for each of the schema's
    // types below `wanted_types`, set for a component (its local fields with it), a singleton (likewise) or an event
    // that's read. NULL, and any type past them: read. The match's entities are always there. The host's to set before
    // each packet, and to keep where it is: a game's taps read it between two packets.
    const uint64_t *wanted;
    uint32_t wanted_types;
    // Which of this machine's local entities the packet carries: those that have a component whose bit is set here
    // (the schema's types below `shown_local_types`), each with the components `wanted` says. NULL: none. The host's,
    // as `wanted` is.
    const uint64_t *shown_local;
    uint32_t shown_local_types;
    // ...and those that are a local prefab's root whose bit is set here, by the prefab's number among the game's
    // (purr_embed_game.prefabs, below `shown_local_prefab_count`): local code's Spawn or Scene.Load of one. NULL: none.
    // Every local entity carried says its prefab where it's the root of one (its row's prefab), however it's shown.
    const uint64_t *shown_local_prefabs;
    uint32_t shown_local_prefab_count;
    // The last packet written again, with what's wanted now: it carries the events the last one did, where a new
    // frame's carries those heard since
    bool again;
    // A packet of its own beside the frame's (purr_embed_inspect): it carries no EVENTS, and writing it leaves the
    // events heard, and which of them are kept, as they were
    bool unheard;
    // Blend confirmed ticks without applying the predicted view's outstanding position or rotation error.
    bool verified;
    // The confirmed worlds the frame presents (purr_view_worlds), of the game's own, for what this machine doesn't predict
    // (predictionRange, Prediction.Owned): `world` has those entities as some older confirmed tick had them, and their rows
    // are written from `far_world`, blended from `far_previous` (NULL: not blended) by `far_alpha`. NULL: as `world` has
    // them. The host's to set before each packet.
    const void *far_world, *far_previous;
    float far_alpha;
    uint64_t far_entities; // The entities of both worlds, as a number (purr_packet_far); 0: can't be named
    bool far_same;         // ...and whether each entity is in the same row of both
    bool far_all_same;     // ...and every slot page matches across drawn, confirmed and confirmed-previous
    // Which pages of the drawn world's slots are the very pages both confirmed worlds have: an entity of such a page is
    // in the same row of all three, and what's written of it is read there (as slot_page_same says of a tick ago)
    uint8_t *far_page_same;
    uint32_t far_page_count, far_page_capacity;
    // How many of the packet's first entities the map of places hasn't got yet (purr_packet_entities_placed)
    uint32_t unplaced;
    // The packet's entities by the slots a world's entity table keeps them in (purr_packet_slots), for a writer that
    // goes through the world's tables: the place of the entity in each slot below `slot_count` (PURR_PACKET_NONE for
    // one the packet hasn't got), and for each place below it the slot of its entity (UINT32_MAX: unknown)
    uint32_t *place_of_slot, *slot_of_place;
    uint32_t slot_count, slot_capacity;
    // ...and the slot the last packet had for each place below `slot_hint_count`: the same entity's in this one,
    // nearly always, which a read of the slot says (purr_packet_slot_hinted)
    uint32_t *slot_hint;
    uint32_t slot_hint_count, slot_last;
    // ...and whether each page of those slots is the very page the tick before has (purr_packet_slots_same): an
    // entity in such a page is where it was a tick ago, and its value then is read from the same row
    uint8_t *slot_page_same;
    uint32_t slot_page_count, slot_page_capacity;
    bool slots_same, slots_were_same; // ...and whether every one is, and was in the last packet
    const purr_entities *slots_now, *slots_before; // ...of these, while the packet is being written
    // The entities of the component being written that a correction is being eased out of (purr_packet_eased): a bit for
    // each place, or that they're too many for it
    uint64_t *eased_places;
    uint32_t eased_capacity;
    bool eased, eased_most;
    // Private to a frame. Only the ordered pass may resume after immutable match components.
    uint32_t pass_size, pass_sections, pass_entities, pass_player;
    bool pass_resume, pass_local_rows;
    // What the packet was written from, by which the next one's bytes are left where they are (Kept parts, below), and
    // by which build of the game
    uint64_t build;
    struct purr_packet_part *parts;  // Each chunk's rows of each component, in the order they're written
    uint32_t part_count, part_last;  // How many this packet has so far, and how many the last one had
    uint32_t part_capacity;
    struct purr_packet_said *said;   // Each component's section: its header as a number, and the stamp it had
    uint32_t said_count, said_last, said_capacity;
    uint64_t section_from;           // The section being written, where its header is, and whether nothing of it was
    uint32_t section_at;
    bool section_same;
    uint32_t stamp;                  // The last one given: kept when the packet is freed, so none is given twice
    uint64_t entities_from, entities_last; // The match's entities: this packet's number, and the last one's
    uint32_t entities_count, entities_stamp;
    bool entities_said;              // Whether this packet has said its own
    uint32_t *live, live_count, live_capacity; // ...how many of them each table gave
    uint64_t parents_from;           // ...and the parents their rows say, by the hierarchy's number
    uint32_t *children, child_count, child_capacity; // The rows that say one
    struct purr_packet_hold *holds;  // What the value being written has in it already, of what can hold itself (purr_packet_hold)
    uint32_t hold_count, hold_capacity, hold_stamp, holding;
    struct purr_packet_fill *fills;  // ...and those of them that are still to be written, each after what holds it
    uint32_t fill_count, fill_capacity;
} purr_packet;

// Whether the packet carries the schema's type `type`
static inline bool purr_packet_wants(const purr_packet *p, const uint32_t type)
{
    return !p->wanted || type >= p->wanted_types || (p->wanted[type >> 6] >> (type & 63u) & 1u) != 0;
}

// Whether the packet carries the local entities that have the schema's component `type`
static inline bool purr_packet_shows_local(const purr_packet *p, const uint32_t type)
{
    return p->shown_local && type < p->shown_local_types && (p->shown_local[type >> 6] >> (type & 63u) & 1u) != 0;
}

// ...and the local entities that are the root of the prefab `prefab` (UINT32_MAX: none)
static inline bool purr_packet_shows_local_prefab(const purr_packet *p, const uint32_t prefab)
{
    return p->shown_local_prefabs && prefab < p->shown_local_prefab_count && (p->shown_local_prefabs[prefab >> 6] >> (prefab & 63u) & 1u) != 0;
}

// Starts the frame's packet: an empty one with room for the header. purr_packet_begin_kept is for a writer that keeps
// parts of the last one (Kept parts, below), where the same build of the game wrote it: `build` is the game's hash.
void purr_packet_begin(purr_packet *p);
void purr_packet_begin_kept(purr_packet *p, uint64_t build);
// `size` more bytes at the end, zeroed, from an 8-byte boundary when `align8`: where they go.
uint8_t *purr_packet_grow(purr_packet *p, uint32_t size, bool align8);
// Another program gave a list of `count` elements where there were `had`: which of those each is, in `at`, or -1 for one that's
// new. One as it was, by `same` (element `i` of what there was, and `n` of what's given), is itself wherever it is now; one that's
// not is the one that was after the one before it, or before the one after it, where that's none of the others.
typedef bool (*purr_embed_same_fn)(const void *of, int32_t i, int32_t n);
void purr_embed_pairs(int32_t *at, int32_t count, int32_t had, purr_embed_same_fn same, const void *of);
// A section of `count` values of `stride` bytes, and for components their rows, at the end: where its values go.
// As for entity rows, fill every row index and value before publishing. Only padding is cleared.
uint8_t *purr_packet_section(purr_packet *p, purr_packet_kind kind, uint32_t type, uint32_t count, uint32_t stride,
                             uint32_t **rows);
// `size` bytes kept in STRINGS: what a field holds for them (0 for none).
uint32_t purr_packet_text(purr_packet *p, const void *bytes, uint32_t size);
// A list's elements of `element` bytes each, side by side, kept in STRINGS: what its field holds (0 for none).
uint32_t purr_packet_list(purr_packet *p, purr_list list, uint32_t element);
// The place among STRINGS of a list (`what` a purr_list) or a map, where it can come to hold itself: with PURR_PACKET_AGAIN
// for one that's there already, and else for `fill` to fill (purr_packet_held) with what it holds, which may say it. That
// runs before the outermost of such calls returns, each after the one that holds it, so they go as deep as they like.
// `type`: which of the game's types of them it's of. An object that's given as a list of none or one is known by its
// number, in `what`, and by its class', with the top bit. Around what such can be in, in another list or map, or in a
// component, purr_packet_holds: once the outermost is done, each is said anew
#define PURR_PACKET_AGAIN 0x80000000u
typedef void (*purr_packet_fill_fn)(purr_packet *p, uint32_t place, const void *what);
uint64_t purr_packet_hold(purr_packet *p, uint32_t type, const void *what, bool map, purr_packet_fill_fn fill);
void purr_packet_held(purr_packet *p, uint32_t place, const void *bytes, uint32_t size);
void purr_packet_holds(purr_packet *p, bool done);
// Room for `count` entities' rows at the end, not zeroed: where they go, each to be written whole. Rows of them
// that aren't written (a table's holes) are given back by taking their bytes off `size`.
uint8_t *purr_packet_entity_rows(purr_packet *p, uint32_t count);
// This frame's exact logical-key map. Null is ignored/missing; registering the
// same key again replaces its place (the selected authoritative view wins).
void purr_packet_entity_place(purr_packet *p, purr_entity entity, uint32_t place);
// ...or all at once: the packet's first `count` entities are each at its own place, in the order of their rows.
// Nothing is mapped until a place is asked for, so a packet nobody asks a place of has no map made.
void purr_packet_entities_placed(purr_packet *p, uint32_t count);
uint32_t purr_packet_find_entity(purr_packet *p, purr_entity entity);
// ...and by slot, with no map: room for a world of `slots` entity slots (purr_entity_slots_used), none placed. The
// writer says each entity's as it writes its row (`place_of_slot`, `slot_of_place`), and asks with
// purr_packet_slot_place what it would have asked the map: an entity's slot is one read where its hash is a search.
void purr_packet_slots(purr_packet *p, uint32_t slots);
// The slot of entity `e` in `t` (purr_entity_slot_index), for the writer of the packet's entity at `place`: the slot
// the last packet had at that place is looked at first (`slot_hint`, what `slot_of_place` was when purr_packet_slots
// made room), and is the entity's wherever the packet's entities are the last one's in the same order. Never
// trusted: a slot that isn't alive with this entity in it costs the read, and the entity is looked up by its key.
static inline uint32_t purr_packet_slot_hinted(const purr_packet *p, const purr_entities *t, const purr_entity e, const uint32_t place)
{
    if (place < p->slot_hint_count) {
        const uint32_t hint = p->slot_hint[place];
        const purr_entity_slot *s = purr_entity_slot_of(t, hint); // One the table hasn't got reads as free
        if (s->state == PURR_ENTITY_ALIVE && purr_entity_equal(s->entity, e)) return hint;
    }
    return purr_entity_slot_index(t, e);
}
// Which pages of `now`'s slots are the very pages `before` has (purr_entities_page_shared), for a writer that blends
// each value with the tick before's: none with no `before`.
void purr_packet_slots_same(purr_packet *p, const purr_entities *now, const purr_entities *before);
static inline uint32_t purr_packet_slot_place(const purr_packet *p, const uint32_t slot)
{
    return slot < p->slot_count ? p->place_of_slot[slot] : PURR_PACKET_NONE;
}
// ...and the local entities', a map of their own
void purr_packet_local_place(purr_packet *p, purr_entity entity, uint32_t place);
uint32_t purr_packet_find_local(const purr_packet *p, purr_entity entity);

// Kept parts
//
// A packet is written over the last one, and most of what it says is what the last one said: an entity that stands is
// the same bytes frame after frame. So the writer says what each part is written from, by the hashes the world's pages
// have already (purr/page.h) and where the part goes, and what would come out as the last packet has it, where it has
// it, is left as it lies. Parts go by their turn: each packet says all of its parts in the same order.
//
// - The match's entities are one part (purr_packet_entities_from, purr_packet_entities_kept, purr_packet_entities_keep),
//   named by the entity table's slots and by who owns each; their parents one of its own (purr_packet_parents_kept).
// - A component's rows are a part for each chunk of a table (purr_packet_rows_due), and in a chunk whose rows are where
//   they were, a 64th of them at a time is written or left. A row is left where its value is the one the last packet was
//   written from and, in a component that blends, the tick before has that value too, now and then: a blend of a value
//   with itself is the same at any alpha.
//
// A section nothing was written in has the stamp it had, in its header's last word, and the match's entities have
// theirs in the packet's: so whoever reads packets leaves alone what has the stamp it had when it last read it. A stamp
// is another number whenever a byte may be another, and 0 where nothing is said. They're counted from a number of the
// packet's own (purr_packet.stamp, which whoever makes the packet may set first), so that one packet's are not another's.
//
// `from` goes on from the number given: 0 where nothing can be named (a page written since the world was hashed).
uint64_t purr_packet_entities_from(const purr_entities *t);
uint64_t purr_packet_columns_from(uint64_t from, const purr_table *t, const purr_columns *c, uint32_t column, uint32_t lanes);
uint64_t purr_packet_columns_from_hashed(uint64_t from, const purr_table *t, const purr_columns *c, uint32_t column, uint32_t lanes);
uint64_t purr_packet_list_from(purr_list list);
static inline uint64_t purr_packet_from(uint64_t from, const uint64_t word)
{
    if (!from) return 0;
    from = (from ^ word) * UINT64_C(0x9E3779B97F4A7C15);
    from ^= from >> 29;
    return from ? from : 1u;
}
// A section that is written or left whole, by a number for all it is written from: a sparse component's, whose rows are
// found by going through the entities, and one with no fields. Whether the last packet has it there, header, rows and
// values (then it is in this one too), and otherwise, once it is written, that it was written from that.
bool purr_packet_section_kept(purr_packet *p, uint32_t type, uint64_t whole);
void purr_packet_section_whole(purr_packet *p, uint32_t type, uint64_t whole);
// The first row from `at` to before `to` with a sparse component, by its presence bytes; `to` where none has. Eight at a
// time: few entities have most of the tags a program sets.
static inline uint32_t purr_packet_present(const uint8_t *presence, uint32_t at, const uint32_t to)
{
    for (uint64_t eight; to - at >= 8u; at += 8u) {
        memcpy(&eight, presence + at, sizeof eight);
        if (eight) break;
    }
    while (at < to && !presence[at]) at++;
    return at;
}
// Whether the last packet's entities are this one's: then they are in it, `count` of them, with `live` (how many each of
// the `tables` gave and its first place) as it was. Otherwise the writer writes them, and says so when it has.
bool purr_packet_entities_kept(purr_packet *p, uint64_t from, uint32_t *live, uint32_t tables, uint32_t *count);
void purr_packet_entities_keep(purr_packet *p, uint64_t from, const uint32_t *live, uint32_t tables, uint32_t count);
// Whether every entity's row says its parent already, by the hierarchy's number. Otherwise no row says one, and the
// writer gives each child's (purr_packet_parent).
bool purr_packet_parents_kept(purr_packet *p, uint64_t from);
void purr_packet_parent(purr_packet *p, uint32_t child, uint32_t parent);
// A chunk's rows of a component about to be written to `rows` and `values`, from the `lanes` columns at `column`
typedef struct purr_packet_rows {
    const purr_table *now;
    const purr_table *before; // The tick before's, NULL where there's none
    const purr_columns *columns;
    uint32_t chunk, column, lanes;
    uint32_t place;       // Its first entity's
    const uint32_t *rows; // Where they go
    const uint8_t *values;
    float alpha;
    bool blends;
    bool corrects; // Whether corrections of it are eased out (purr_packet_eased)
    bool named;    // False where the rows are of more than the pages (some entities are hidden)
    // Where some rows may be drawn from the confirmed worlds (purr_packet.far_world): the same table there and a tick
    // before (NULL: not blended), and the column of `now` that says which rows are. `far_now` NULL: none may
    const purr_table *far_now, *far_before;
    uint32_t far_column;
    // Of purr_packet_rows_due: which 64ths of the chunk are to be written, `1 << shift` rows each, of its `count`
    uint64_t due;
    uint64_t apart; // ...and which have an entity whose value isn't its row's blended with the same row of the tick before
    uint32_t shift, count;
    uint32_t from, to; // The rows to write now (purr_packet_rows_run)
    bool paired;       // ...each its row's value blended with the same row of the tick before
    bool far_none;     // ...no row of this chunk is drawn from the confirmed worlds
    bool far_all;      // ...every row of this chunk is drawn from the confirmed worlds at the same row
} purr_packet_rows;
void purr_packet_rows_due(purr_packet *p, purr_packet_rows *r);
// Before any component's rows, in a packet with a `far_world`: the entities of the world drawn, of that one and of the
// one it's blended from (NULL: not blended)
void purr_packet_far(purr_packet *p, const purr_entities *drawn, const purr_entities *confirmed, const purr_entities *before);
// Before a component's rows, where it has corrections (NULL: none) of the entities of `t`: theirs are written each time
void purr_packet_eased(purr_packet *p, const purr_attached *corrections, const purr_columns *columns, const purr_entities *t);
// The next rows of the chunk to write, `from` to before `to`: false when there are no more. The entities passed over on
// the way are counted into `k`, the rows of the section so far, and `place`. With `paired`, each of the rows is where
// it was the tick before, of the entity it was, none jumped since and none has a correction: a value is blended with what
// its row held then, and that's all.
bool purr_packet_rows_run(purr_packet_rows *r, uint32_t *k, uint32_t *place);
// Rows were written that no part says (this machine's own entities'): the section is another
static inline void purr_packet_section_written(purr_packet *p) { p->section_same = false; }
// Gathers `count` contiguous hole-free rows starting at `from` across `lane_count` 4-byte lanes
// into `rows` (filled with `place .. place + count - 1`) and `values`, four rows and four lanes at a time.
void purr_packet_gather_rows4(const uint8_t *const *restrict lanes, uint32_t from, uint32_t count,
                              uint32_t lane_count, uint32_t place, uint32_t *restrict rows, uint8_t *restrict values);
// The component's section is written: gives it its stamp
void purr_packet_section_said(purr_packet *p);

// Ends the packet: STRINGS, then the header's counts.
void purr_packet_end(purr_packet *p, uint64_t hash, bool in_match, uint32_t tick, uint32_t verified_tick, float alpha,
                     uint32_t entities);
void purr_packet_free(purr_packet *p);

// The events a machine heard
//
// A game's taps (purrc --embed) keep each event here as its local handlers hear it, and each packet carries what's kept,
// until the other program takes one (purr_embed_view): a program whose frames go on while it reads none of them, as a
// browser's tab in the background, hears it all when it's back. What's kept has a limit, past which the oldest go; never
// what the last frame heard, however much that is.
#define PURR_HEARD_KEPT 1024u
#define PURR_HEARD_KEPT_BYTES (4u << 20)

typedef struct purr_packet_heard {
    purr_packet kept;  // The EVENTS records (each one's last word: where its text begins), and their text as STRINGS
    uint32_t count;    // How many
    uint32_t packed;   // ...of which the last packet written has these first ones
    uint32_t taken;    // ...and the other program took these first ones: they go as the next is heard, or the next frame's
                       // packet is written, and till then the same packet written again (purr_packet.again) has them again
    uint32_t dropped;  // How many went for the limit since a packet was last taken
    uint32_t from;     // Where the text of the event being kept begins
    bool again;        // Some of those taken stay for the next packet (purr_packet_heard_again)
    const uint64_t *wanted; // Which events the other program hears (the last packet's purr_packet.wanted)
    uint32_t wanted_types;
} purr_packet_heard;

// Whether an event of the schema's type `type` is kept. Its value's text and containers then go into `h->kept`, and
// purr_packet_hear keeps the event itself.
bool purr_packet_hears(purr_packet_heard *h, uint32_t type);
void purr_packet_hear(purr_packet_heard *h, uint32_t type, bool verified, purr_entity target, uint32_t tick, const void *value,
                      uint32_t size);
// What `out` carries of it, for whoever writes the packet: at its start, before anything of its own is in STRINGS, so that
// what's kept has the packet's own handles; and once its entities are placed, by their slot in `entities`, the table of the
// world whose entities the packet has by slot (purr_packet_slots), or without one by the packet's map. Nothing is heard
// outside a match, and a packet of its own (purr_packet.unheard) leaves what's kept as it is.
void purr_packet_heard_begin(purr_packet_heard *h, const purr_packet *out, bool in_match);
void purr_packet_heard_strings(const purr_packet_heard *h, purr_packet *out);
void purr_packet_heard_write(purr_packet_heard *h, purr_packet *out, const purr_entities *entities);
// The other program has the last packet. How many events the limit dropped since it last had one.
uint32_t purr_packet_heard_taken(purr_packet_heard *h);
// It has nothing to hear these of them by yet, at `events` in it, rising: the next packet has them first, as they were, and
// says so of each (PURR_PACKET_EVENT_AGAIN). They are for that packet alone, unless it isn't taken, or asks again.
void purr_packet_heard_again(purr_packet_heard *h, const uint32_t *events, uint32_t count);

// What a value is and how a packet, a command, a worker's inputs and local state have it, for another language to read
// and write: said by the compiler, so nobody reads it out of a type's name.
typedef enum purr_shape_kind {
    PURR_SHAPE_OTHER = 0, // What another language can't read, as a C library's state: its bytes
    PURR_SHAPE_BOOL = 1,  // A byte, 0 or 1
    PURR_SHAPE_BYTE = 2,
    PURR_SHAPE_CHAR = 3, // A Unicode code point, 32 bits
    PURR_SHAPE_INT = 4,  // `dim` ints, 2 to 4 of them a vector; floats and doubles alike
    PURR_SHAPE_LONG = 5, // 64 bits
    PURR_SHAPE_FLOAT = 6,
    PURR_SHAPE_DOUBLE = 7,
    PURR_SHAPE_QUATERNION = 8,     // Four floats: x, y, z, w
    PURR_SHAPE_COLOR = 9,          // ...r, g, b, a
    PURR_SHAPE_RECT = 10,          // ...x, y, width, height
    PURR_SHAPE_MATRIX = 11,        // `dim` columns of `dim` floats
    PURR_SHAPE_DOUBLE_MATRIX = 12, // ...of doubles
    PURR_SHAPE_ENUM = 13,          // A member's number, in 1, 2 or 4 bytes. `ref`: which of the schema's enums
    PURR_SHAPE_PREFAB = 14,        // ...of the enum of the game's prefabs: which one, from 1, and 0 for none
    PURR_SHAPE_STRUCT = 15,        // `ref`: which of the schema's types
    PURR_SHAPE_OPTIONAL = 16,      // A `T?`: a struct (`ref`) of a `value`, whose shape is `item`, and whether there is one, `ok`
    PURR_SHAPE_TEXT = 17,          // The place of its entry in STRINGS and one, 0 for an empty one: as for each of the next four
    PURR_SHAPE_LIST = 18,          // ...its entry `item`s side by side
    PURR_SHAPE_MAP = 19,           // ...a count and a zero, its keys, `item`s side by side (to 8 bytes), then its `value`s
    PURR_SHAPE_SET = 20,           // ...without values
    PURR_SHAPE_GRID = 21,          // ...the chunks it has of `item`s
    PURR_SHAPE_ARRAY = 22,         // `count` `item`s side by side, where it is
    PURR_SHAPE_ENTITY = 23,        // Its birth and lineage, 64 bits each; zeros for none
    PURR_SHAPE_LOCAL_ENTITY = 24,  // ...an entity of this machine's own
    PURR_SHAPE_PLAYER = 25,        // A player's number, 32 bits
    PURR_SHAPE_OBJECT = 26,        // An object of the program the game is in, by the number that program gave it, 64 bits
} purr_shape_kind;
// The word a schema and an outline say it by, as "map"
const char *purr_shape_word(purr_shape_kind kind);

typedef struct purr_embed_shape {
    const char *type; // As the game's types are named: `Map<string, List<int>>`
    uint32_t size;    // One value's bytes
    uint32_t count;   // An array's items
    int32_t ref;      // A type's or an enum's place in the schema, or -1
    int32_t item, value; // The shapes of what it holds, which are before it in the table, or -1
    uint8_t kind;     // purr_shape_kind
    uint8_t dim;      // A number's or a vector's lanes, a matrix's columns, a grid's axes; 0 for what has none
} purr_embed_shape;

// A game's table of them, for another language (purr_embed_game) and for a dev build's inspector (purr/inspect.h)
typedef struct purr_shapes {
    uint32_t count;
    const purr_embed_shape *items;
    const uint16_t *fields; // The shape of each field of each of the types, in their order: the layout's, then any others
} purr_shapes;
// The one at `i`, or NULL
const purr_embed_shape *purr_shape_at(const purr_shapes *shapes, int32_t i);
// Where a type's fields' begin in `fields`, for one of the layout's; NULL for another, or with no table
const uint16_t *purr_shapes_of(const purr_shapes *shapes, const purr_layout *layout, int32_t type);

struct purr_views; // purr/views.h

typedef struct purr_embed_named {
    const char *name;
    int32_t type; // The layout's type
} purr_embed_named;

// A field of a layout's type, by its place among the type's
typedef struct purr_embed_field {
    int32_t type, field;
} purr_embed_field;

// A local worker another program starts (`[Embed] local worker`): its name, and the schema's types of its inputs (a
// value of its parameters side by side, by their names) and of its result (a value of one field, `value`). -1 for a
// worker that takes nothing, and for one that returns nothing.
typedef struct purr_embed_worker {
    const char *name;
    int32_t inputs, result;
} purr_embed_worker;

// What purr_embed_game.work_take says of an invocation
enum {
    PURR_EMBED_TAKE_RUNNING = 0, // Not done yet, or its result waits for the frame's transfers: ask again
    PURR_EMBED_TAKE_DONE = 1,    // `out` has what it returned, and the invocation is over
    PURR_EMBED_TAKE_GONE = 2,    // The local state's workers haven't it: they were made again (a reload, a restore)
};

// The front end a game's code came through (frontends/registry.json; purrc's diag_host, in its order)
typedef enum purr_front {
    PURR_FRONT_PURR, // Purr as it was written: a test's
    PURR_FRONT_UNITY,
    PURR_FRONT_GODOT,
    PURR_FRONT_GODOT_CSHARP,
    PURR_FRONT_WEB,
    PURR_FRONT_UNREAL,
    PURR_FRONTS
} purr_front;

typedef struct purr_embed_game {
    uint32_t component_count; // The match's components, by the layout's type: what the packet's sections say
    const int32_t *components;
    const int32_t *component_locals; // ...each one's local fields, or -1
    const bool *component_scenes;    // ...whether it's a scene's: the tag of the entities a loaded scene holds
    uint32_t singleton_count;
    const int32_t *singletons;
    const int32_t *singleton_locals;
    uint32_t command_count;
    const purr_embed_named *commands;
    uint32_t scene_count; // Scenes a match can start in, by name
    const char *const *scenes;
    uint32_t prefab_count;
    const char *const *prefabs;
    purr_shapes shapes; // Of the schema's types: the layout's, then extra_types
    // Types the layout hasn't, the commands' and then the events' this program hears: the schema numbers them after
    // the layout's, in this order
    uint32_t extra_type_count;
    const purr_layout_type *extra_types;
    const uint8_t *enum_sizes; // The bytes a value of each of the layout's enums takes: 4, or what `: byte` keeps it in
    // Writes the frame's packet: `world` blended from `previous` by `alpha`, as views see it, with this machine's
    // `local` state. `world` NULL outside a match, where the packet has the local singletons alone, and with `previous`
    // the world the last match left (purr_session_over), the singleton marked [MatchResult] as that has it.
    void (*view)(const void *world, const void *previous, float alpha, const void *local, uint32_t verified_tick,
                 purr_packet *out);
    // Sends a command from another program, as local code's Send: `type` the schema's, to the entity `target` (birth and
    // lineage; zeros for none), `value` its bytes, and for one holding text or lists, theirs after them as STRINGS
    // lays them out (u32 count, its {offset, length} entries, the bytes), each field holding its entry's place + 1, 0
    // for empty. PURR_COMMAND_SENT, or why it isn't: one too big for a command (_TEXT) is refused, which local code's
    // Send would end the program for.
    purr_command_result (*command)(void *local, int32_t type, uint64_t target_birth, uint64_t target_lineage,
                                   const void *value, uint32_t size);
    // A purr_start for the scene named `scene`: false for none of that name.
    bool (*start)(void *start, const char *scene);
    // The game's schema as JSON (purr_schema_json) into `out`, as much as `capacity` holds with its NUL: its length
    uint32_t (*schema)(char *out, uint32_t capacity);
    // A match component's, a command's or a local singleton's of the game's value with its fields' declared defaults
    // into `out`, its text and lists empty: false for a type that's none of those or a size that isn't its.
    bool (*defaults)(int32_t type, void *out, uint32_t size);
    // The match's events whose records the packet carries (EVENTS), by the schema's type
    uint32_t event_count;
    const purr_embed_named *events;
    // Gives a local field what another program has for it: the `size` bytes of `value` into the field at `offset` of
    // the local fields `type` (the layout's: a component's, of the entity `birth`/`lineage`, or a singleton's; or, by
    // a component's own type, the component of the local entity `birth`/`lineage`, all of whose fields are local).
    // Only a field that's one of that program's own objects takes one (a UnityEngine.Mesh, Material or AudioClip),
    // its value a purr_external_ref, which is all the game's local state takes this way: false for any other type,
    // offset or size, and for no entity where one is needed.
    bool (*set_local)(void *local, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage, const void *value,
                      uint32_t size);
    // Writes local state from another program: the whole of the local fields `type` (the layout's: a component's, of
    // the entity `birth`/`lineage`, or a match singleton's), of a local singleton of the game's, or, by a component's
    // own type, of the component of the local entity `birth`/`lineage`, as the view packet lays them out, their text
    // and containers after them as a command's are (u32 count, its {offset, length}
    // entries, the bytes), each held as its entry's place + 1, 0 for empty, and PURR_EMBED_KEEP (0xFFFFFFFF) for one
    // left as it is. Lists are their elements side by side, maps and sets and grids as the packet's STRINGS has them
    // (a grid's chunks of any size). The other program's own objects and Purr's own structs keep what they have
    // (purr_embed_local_object gives an object), and inside a container they're zero; a bool that isn't 0 or 1 and a
    // char that's no character are their zero. All or nothing: false, with nothing written, for a type that's no such
    // local state, too few bytes, no entity where one's needed, a handle past what follows, text that isn't UTF-8, or
    // a container that isn't what it says, and for a local entity that isn't there or hasn't the component.
    // By an input's type (one of `inputs`, zeros for the entity), the input this machine sends: its Sample starts from the
    // value last set rather than from its fields' defaults, and may change it. A bool set true since the last sample is true in
    // the next one even if it was set false after, so a press between two ticks isn't lost.
    bool (*write_local)(void *local, int32_t type, uint64_t birth, uint64_t lineage, const void *value, uint32_t size);
    // Writes a single field at `offset` of the local state `type` (same types and tail layout as write_local), without
    // reading or touching its sibling fields.
    bool (*write_local_field)(void *local, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage, const void *value,
                              uint32_t size);
    // Reads a single field at `offset` of the local state `type` into `out` (plain bytes, UTF-8 text, or elements side
    // by side of a plain List<T>). False where the entity has no local state attached or the field isn't flat-readable.
    bool (*read_local_field)(const void *local, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage, purr_packet *out);
    // Components on local entities: each one's local placement (a type of the layout's beside the component's own, of
    // the same value, which the local world keeps) and the component it places, which is what the packet's sections,
    // write_local and set_local name it by
    uint32_t placement_count;
    const int32_t *placements;
    const int32_t *placement_of;
    // The game's [Embed] views, which its frame (purr_host_game.frame) doesn't run: the other program has them run
    // after its own views of the frame (purr_embed_late_views), with the frame's worlds, local state and devices, as
    // the frame would have them. When `entities` is non-NULL, per-entity [Embed] views run only on those `entity_count`
    // entities; when NULL, on every matching entity. NULL for a game with none.
    void (*late)(const void *world, const void *previous, float alpha, const void *verified, const void *verified_previous,
                 float verified_alpha, void *local, struct purr_views *views, const purr_entity *entities, uint32_t entity_count);
    // Writes the field at `offset` of a match component (its own type, of the entity birth/lineage) or a match
    // singleton (zeros) into `world`, a world of this game's, with what write_local_field takes (its text and
    // containers after it, each made the world's own as the game's assignment makes them): a field of plain bytes
    // takes exactly its size. The game's components and singletons of the match and Transform; Purr's own others, a
    // [Native] field and what write_local keeps are Purr's. All or nothing: false, with nothing written, for any other
    // type, offset or size, an entity that hasn't the component, or bytes that aren't the field's.
    bool (*write_match_field)(void *world, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage, const void *value,
                              uint32_t size);
    // The same between two ticks of a match, as a tick would have changed it: the handlers that watch the field
    // (Changed<...>) run on `world` until nothing they watch changes, and what local handlers hear of it all goes into
    // `events` (purr/events.h), if any, as purr_game.tick_events records a tick's.
    bool (*edit_match_field)(void *world, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage, const void *value,
                             uint32_t size, purr_event_log *events);
    // Adds a command to the opening of `start`, a purr_start: commands the match takes as its first player sent them,
    // before anything of its start, so their handlers run before its scene's EarlySpawned handlers. `type` and `value`
    // as `command` takes them, of a command with no text or lists. False for any other, or an opening with no room
    // left for it (PURR_START_OPENING bytes). NULL for a game with no such command.
    bool (*opening)(void *start, int32_t type, const void *value, uint32_t size);
    // Main's place in `scenes`, where a start of Main names it (Session.Start() does), or -1 where none does; a
    // purr_start's scene -1 is Main's too (start's for NULL)
    int32_t main_scene;
    // The local singleton PurrCameraNow's type (a purr_camera_sent, purr/player_camera.h), which the input's Sample
    // copies; -1 for a game whose input carries no camera
    int32_t player_camera;
    // The game's [Embed(n)] views, the native passes the other program runs between passes of its own views
    // (purr_embed_view_pass): pass `pass`'s views (1 to pass_count), in their order, with the frame's worlds, local
    // state and devices, as the frame would have them. NULL, and pass_count 0, for a game with none.
    void (*pass)(const void *world, const void *previous, float alpha, const void *verified, const void *verified_previous,
                 float verified_alpha, void *local, struct purr_views *views, uint32_t pass);
    uint32_t pass_count;
    // The game's `[Embed] local worker`s, which another program starts as local code's call does: on a worker thread
    // of the frame's pool, with copies of what it's given, nothing of it the match's. NULLs, and worker_count 0, for a
    // game with none.
    uint32_t worker_count;
    const purr_embed_worker *workers;
    // Starts `worker` (its place in `workers`) at `priority` (purr/worker.h's PURR_WORKER_*) with `value`, its inputs:
    // the `size` bytes of its inputs' type, their text and containers after them as write_local takes them. Its
    // ticket, and in `group` which of the local state's worker groups has it (purr_workers_serial): both are what
    // the other three take. 0 with `refused` false while the priority has no room (purr_worker_can_reserve_at): ask
    // again after a frame. 0 with `refused` true for no such worker or bytes that aren't its inputs. After the local
    // state's first frame, which gives it the pool.
    uint32_t (*work)(void *local, uint32_t worker, uint32_t priority, const void *value, uint32_t size, uint64_t *group,
                     bool *refused);
    // What became of it (PURR_EMBED_TAKE_*). Done: `out` is a packet of one SINGLETON section, the worker's result
    // type's (no section for a worker that returns nothing), its text and containers in STRINGS as a view packet has
    // them, and the ticket is no more.
    uint32_t (*work_take)(void *local, uint32_t worker, uint32_t ticket, uint64_t group, purr_packet *out);
    // Abandons it (purr_worker_forget): one that waits never starts, one that runs stops at its next safe point.
    void (*work_forget)(void *local, uint32_t ticket, uint64_t group);
    // Gives it another priority (purr_worker_priority).
    void (*work_priority)(void *local, uint32_t ticket, uint64_t group, uint32_t priority);
    // Supply the pool and renew transfer budgets without running a game frame.
    void (*work_frame)(void *local, const purr_jobs *jobs);
    // The other program has the last packet `view` wrote, and its events: purr_packet_heard_taken's. NULL for a game with
    // no events it hears.
    uint32_t (*taken)(void);
    // ...of which the next one has these again (purr_embed_hear_again): purr_packet_heard_again's. NULL as `taken` is.
    void (*hear_again)(const uint32_t *events, uint32_t count);
    // Whose words the host says a refused Session call in (purr_front): the front end that lowered the game
    uint32_t front;
    // The types write_local takes as what this machine sends: the game's input, or each of its several, set on its own.
    // The layout's input is then a type of the compiler's, with a field of each. NULL, and 0, for a game with none.
    uint32_t input_count;
    const int32_t *inputs;
    // Those of their fields that are movement ([Accumulate]; the schema's "accumulate"): write_local adds one to what was
    // set of it since the last Sample, which takes it all, so whoever keeps an input to set it again keeps none of it.
    // NULL, and 0, for a game with none.
    uint32_t accumulate_count;
    const purr_embed_field *accumulates;
    // Adds who is in the match in `world` to `out`: the PurrEmbedPlayers every game built for another program has
    void (*players)(const void *world, purr_player_set *out);
    bool development; // A development build (purrc --dev), not one that players get
    // The match this machine's state is beside (NULL: none) and the one the server has confirmed, for the next call of
    // write_local, write_local_field or read_local_field: that state can have objects of the match's (purr/store.h). NULL
    // for a game where it has none.
    void (*beside)(const void *world, const void *verified);
    const purr_layout *layout; // Of the packets' values: where the match has objects in its store, one with what they hold there
} purr_embed_game;

// The schema another program binds a game by, as JSON: the layout's types with their fields' offsets, what each
// is (a component, a singleton, a component's or singleton's local fields, a component's local placement with the
// component it places ("of"), a command or an event after the layout's, or a struct), whether a component is a scene's,
// a component's or command's default value (its bytes as hex), its enums (each with the bytes one of its values takes),
// commands, events, prefabs and scenes. `shapes` has what each field's value is and holds (purr_embed_shape), a field's
// `shape` its place there; a field's `kind` is `plain`, `int`, `float`, `long`, `double`, `byte`, `bool`, `enum`, `struct`,
// `text`, `list`, `map` (a set's too), `grid` or `entity`, and `ref` and `element` what a list's items are and take. An int
// that says what its struct is one of ([Kind]) has in `kinds` which of the enums names its numbers. Into `out`, as much as
// `capacity` holds with a NUL; returns its whole length, so a call with no room says how much to make. `hash` is the game's, which its view packets say; `types_hash` is of its types alone
// ("typesHash"), which code written from the schema is held to: a game whose entities have other components together
// (an object given a collider in a scene) has another `hash` and the same types. "numbers" says which numbers it gives its
// assets, scenes and their objects (purr_layout.numberings), for a file beside the game that goes by them: two builds
// that say the same number them alike. None for a game that numbers nothing.
#define PURR_SCHEMA_ABI 2u

// The shape of what the worker at `worker` of `embed->workers` takes and returns, with every type and enum it reaches:
// the same number in two builds whose bytes of them are the same, whatever else of the game is another. 0 for no such
// worker. The schema says it of each ("shape").
uint64_t purr_embed_worker_shape(const purr_layout *layout, const purr_embed_game *embed, uint32_t worker);
// Parallel to commands in development builds only. -1 is global, -2 matches any entity.
typedef struct purr_dev_command {
    bool dev, owned;
    int32_t target;
} purr_dev_command;

uint32_t purr_schema_json(const purr_layout *layout, const purr_embed_game *embed, uint64_t hash, uint64_t types_hash,
                          const char *game, uint32_t tick_rate, const purr_dev_command *dev, char *out, uint32_t capacity);
