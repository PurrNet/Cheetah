#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/delta.h"
#include "purr/net.h"
#include "purr/page.h"

// Resident state: the memory of a C library that keeps a big state between
// calls (a physics world), kept by the world instead of serialized into it.
//
// The library allocates everything it owns from an arena the engine keeps at
// a fixed address for the whole process (or from one of several: Several
// arenas of a kind, below), and says what it may have written
// (purr_arena_touch). When its tick is done it commits (purr_arena_commit):
// every touched page is copied into the purr_resident of the world that
// ticked, pages the world shares with its snapshots like every other page,
// and a page nothing touched stays the one the world had. Before a tick of a
// world whose stamp isn't the arena's, the library restores
// (purr_arena_restore): the pages that differ from what the arena holds, by
// identity, are copied back in. So a rollback costs the pages of the ticks
// between, and nothing is written out.
//
// The arena's bytes are this process's own: they hold pointers, and threads
// allocate in whatever order they get there. Nothing of them is hashed or
// sent. What the match agrees on is the digest the library writes with each
// commit, which the world's hash covers with the stamp, and a machine that
// has none of the state is sent canonical bytes the library writes itself
// (purr_resident_kind.pack), only when a world is packed: a join, a resync,
// a migration, a reload. A machine that has the state, or one near it, is
// sent nothing of it, or the pieces of those bytes it lacks (The field in a
// delta, below).

enum {
    PURR_ARENA_PAGE_SHIFT = 14,
    PURR_ARENA_PAGE = 1u << PURR_ARENA_PAGE_SHIFT, // 16 KiB, a page as the world keeps them
    PURR_ARENA_DEFAULT = 64u << 20,                // Bytes an arena has unless its kind says
    PURR_ARENA_USER = 256,                         // Bytes of its first page the library keeps its own things in
    PURR_RESIDENT_KINDS = 8,                       // Kinds a process can have
    PURR_RESIDENT_PIECE = 4096,                    // Bytes of a piece of the canonical bytes, in a delta
    PURR_RESIDENT_CUTS = 31,                       // Places a kind can say its canonical bytes are cut at
};

typedef struct purr_arena purr_arena;

// The pages a resident keeps: a table shared between a world and its
// snapshots until one commits into it.
typedef struct purr_resident_pages {
    uint32_t refs;
    uint32_t count; // Pages the state spans
    purr_page *page[]; // Each NULL until it was touched once
} purr_resident_pages;

// The field: what generated code copies, frees, hashes (`stamp` and `digest`
// only) and packs (through the kind's functions). Zeroed, it holds nothing.
typedef struct purr_resident {
    purr_resident_pages *pages; // This machine's, or NULL
    uint64_t kind;              // Which library's: its registered name's hash, or 0
    uint64_t stamp;             // Which state, the library's own numbering
    uint64_t digest;            // What the match agrees on of it
} purr_resident;

enum { PURR_RESIDENT_HASHED = 16 }; // Where `stamp` starts: the 16 bytes the hash covers

// A kind of resident state, registered by the library as it loads.
typedef struct purr_resident_kind {
    const char *name;     // Unique, and the same across builds: "Box3D"
    uint32_t arena_bytes; // 0 for PURR_ARENA_DEFAULT
    // The canonical bytes of the state `r` names, for a machine that has none
    // of it: the library restores `r` into its arena first if it has to.
    void (*pack)(void *context, const purr_resident *r, purr_writer *w);
    // Makes the arena's state from `size` canonical bytes and commits it into
    // `r` (which is zeroed but for its kind). False when the bytes aren't it.
    bool (*unpack)(void *context, purr_resident *r, purr_reader *rd, uint32_t size);
    // The arena was taken over by this build of the library (a hot reload),
    // with the state the last build left: set what of the library's own is
    // kept in it again (callbacks, and anything that pointed into the last
    // build's code or constants).
    void (*relink)(void *context, purr_arena *arena);
    void *context;
    // Where `size` canonical bytes are cut into sections, for a delta (The
    // field in a delta, below): the places, in order, where a part of them
    // starts whose bytes stay what they were when a part before it grows or
    // shrinks (an array of bodies, then one of contacts). Up to `most` of
    // them into `cuts`; gives how many. Read from the bytes alone, so that
    // the same bytes are cut the same on every machine, and the bytes may be
    // any: places out of order or past `size` make one section of them. NULL
    // for bytes that are one section.
    uint32_t (*cuts)(void *context, const uint8_t *bytes, uint32_t size, uint32_t *cuts, uint32_t most);
    // The canonical bytes for a machine with the same assets (purr_list_asset), which makes what the library made of
    // them itself: a level's collision meshes by the assets they were cooked from. `shorten` writes that, and gives
    // false where nothing of them is an asset's. `lengthen` writes the canonical bytes again from it, each the same, or
    // gives false: what comes out is held to a hash of them. Both NULL, or neither.
    bool (*shorten)(void *context, const uint8_t *bytes, uint32_t size, purr_writer *w);
    bool (*lengthen)(void *context, purr_reader *rd, purr_writer *w);
} purr_resident_kind;

// Registers `kind` (copied) under its name, or replaces the one of that name:
// a library loaded again registers again. Gives the kind's number, the name's
// hash, which a world's resident names it by.
uint64_t purr_resident_register(const purr_resident_kind *kind);
uint64_t purr_resident_kind_of(const char *name);

// What the game's own collision meshes and terrain come to once they're cooked, in bytes, with room to spare: said by
// the generated code as it loads, from what the build read of them, so it's the same number wherever the game plays,
// and a physics library makes room by it. 0 where nothing said it.
void purr_collision_room_is(uint32_t bytes);
uint32_t purr_collision_room(void);

// ---------------------------------------------------------------------------
// The registry of arenas, which outlives a build of the game's library: it
// rides in the local state, which the host keeps, and the library adopts it
// as it loads (generated code does, from purr_local_init and the reload's
// rebinding). Without one adopted, the engine uses one of its own.

typedef struct purr_residents {
    uint64_t kind[PURR_RESIDENT_KINDS];
    purr_arena *arena[PURR_RESIDENT_KINDS];
} purr_residents;

void purr_residents_adopt(purr_residents *table);
// Stops using this local registry before its storage is cleared or freed.
// The process keeps its arenas, which the next adopted registry takes over.
void purr_residents_release(purr_residents *table);

// The kind's arena, made the first time it's asked for. A kind nothing
// registered gets one of the default size.
purr_arena *purr_resident_arena(uint64_t kind);

// ---------------------------------------------------------------------------
// Several arenas of a kind.
//
// A client that predicts goes to and fro between two states, the last
// confirmed one and the one furthest ahead, and a server in its process has a
// third. With one arena each turn copies whatever the ticks between them
// wrote, both ways. With one for each, a state is found where its last tick
// left it. That's for a library that can take its state to another address:
// where a page was made in another arena, it sets the pointers in it
// (purr_arena_restore, purr_arena_others). One that can't has the one arena
// purr_resident_arena gives.
//
// Each more is the memory of one more state, so there's one until a state
// is asked for again that was just put out for another, at a cost worth the
// memory, and one nothing has asked for in a while is let go of.

enum {
#if defined(__wasm__) || defined(__ANDROID__) || defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
    PURR_ARENAS_MOST = 3,
#else
    PURR_ARENAS_MOST = 8,
#endif
};

// The arena to have the state `r` in: the one that holds it (purr_arena_is),
// or the one to restore it into. By one thread at a time, as a restore is.
purr_arena *purr_resident_arena_for(uint64_t kind, const purr_resident *r);
// Which of its kind's arenas it is, from 1 to PURR_ARENAS_MOST.
uint32_t purr_arena_number(const purr_arena *a);
// The memory of the kind's other arenas, PURR_ARENAS_MOST - 1 at the most: how
// many. What's at one's `base` is at this arena's own (purr_arena_page_at 0)
// in a page restored from it.
typedef struct purr_arena_range {
    const void *base;
    size_t bytes;
} purr_arena_range;
uint32_t purr_arena_others(const purr_arena *a, purr_arena_range *out);
// Lets go of what every arena of the kind holds, as when a program starts.
void purr_resident_arenas_drop(uint64_t kind);
// How many hold a state or are kept for one, and the memory they take.
uint32_t purr_resident_arenas(uint64_t kind, size_t *bytes);
// For tests: `most` arenas a kind at the most (0: as many as there can be). With
// `turns` a state goes to another one each time it's asked for, and the memory
// of the one it was in is given back, so nothing can still point there.
void purr_resident_arenas_test(uint32_t most, bool turns);

// ---------------------------------------------------------------------------
// The arena. Its first page holds the allocator's own state and
// PURR_ARENA_USER bytes for the library (purr_arena_user), aligned to 4, which
// commits and restores carry like any page.

// `size` bytes, from any thread, aligned to 64 at the least (a block under
// half a page is aligned to its size rounded up to a power of two, a bigger
// one to a page). Running out stops the program, naming the kind. A new
// block counts as touched whole. Freeing says the size it was asked with.
// Pages given back are nobody's: a commit keeps none of them until they're asked
// for again.
void *purr_arena_alloc(purr_arena *a, size_t size);
void purr_arena_free(purr_arena *a, void *p, size_t size);
// realloc: a new block with the first `old_size` bytes of `p`, which is freed.
void *purr_arena_realloc(purr_arena *a, void *p, size_t old_size, size_t size);

// Whether `p` is in the arena.
bool purr_arena_holds(const purr_arena *a, const void *p);
void *purr_arena_user(purr_arena *a);
const void *purr_arena_user_read(const purr_arena *a);
uint64_t purr_arena_stamp(const purr_arena *a); // What the arena holds: the last commit's or restore's stamp, 0 for nothing

// What may have been written: `size` bytes from `p`, from any thread.
void purr_arena_touch(purr_arena *a, const void *p, size_t size);
// A block that nothing has written since it was committed (a level's collision
// mesh, which never changes): the next purr_arena_touch_all leaves its pages
// out, but those touched already or shared with other blocks. Said right
// before that call, by the thread that makes it.
void purr_arena_keep(purr_arena *a, const void *p, size_t size);
// Everything the arena has handed out, but what was just said to be kept.
void purr_arena_touch_all(purr_arena *a);

// Copies every touched page into `r` (which keeps `kind`, `stamp` and
// `digest` too), and clears the touches. `r` is the world's that ticked.
void purr_arena_commit(purr_arena *a, purr_resident *r, uint64_t stamp, uint64_t digest);
// The same, but a touched page that holds what `r`'s page there holds isn't
// copied where a snapshot has that page: it stays `r`'s, shared with them, and
// a restore finds it where it is. For a library that touches more than it wrote
// (whole arrays, where a few of their elements changed): the state it leaves
// is the same, at a comparison for each touched page where the other costs a
// copy. One that touched what it wrote, most of which changed, commits with
// the other and compares nothing. Gives how many pages it copied.
uint32_t purr_arena_commit_changed(purr_arena *a, purr_resident *r, uint64_t stamp, uint64_t digest);

// Whether the arena holds exactly the pages `r` has: nothing a restore would copy.
bool purr_arena_is(const purr_arena *a, const purr_resident *r);

// Makes the arena the state `r` holds: the pages that differ from what it
// holds are copied in, discarding any touched, uncommitted writes. A resident
// with no pages empties the arena. True when a page copied in was made in
// another arena of the kind: its pointers are to that one's memory
// (purr_arena_others), and the library has to set them.
bool purr_arena_restore(purr_arena *a, const purr_resident *r);

// For tests: whether every page `r` has is what the arena holds there,
// byte for byte, and which page differs first (-1 for none). Pages another
// arena made aren't looked at.
int64_t purr_arena_differs(const purr_arena *a, const purr_resident *r);

// What's been handed out, in bytes, and the arena's pages in use; how many of
// those are touched and uncommitted; and where page `i` starts.
size_t purr_arena_used(const purr_arena *a);
uint32_t purr_arena_pages(const purr_arena *a);
uint32_t purr_arena_touched(const purr_arena *a);
const void *purr_arena_page_at(const purr_arena *a, uint32_t i);

// ---------------------------------------------------------------------------
// What generated code calls for the field.

void purr_resident_copy(purr_resident *to, const purr_resident *from);
void purr_resident_free(purr_resident *r);
static inline uint64_t purr_resident_hash(const uint64_t h, const purr_resident *r)
{
    return purr_hash_more(h, &r->stamp, 2u * sizeof(uint64_t));
}
// The canonical bytes: a kind nothing registered packs as nothing.
uint32_t purr_resident_packed_size(const purr_resident *r);
void purr_resident_pack(const purr_resident *r, purr_writer *w);
bool purr_resident_unpack(purr_resident *r, purr_reader *rd);

// ---------------------------------------------------------------------------
// The field in a delta (purr/delta.h), where generated code packs a world as
// what changed from another.
//
// From a base that has the state, the delta has nothing of it, and the reader
// keeps its base's pages. Of a base both sides have, that's one with the same
// table of pages (a table is written only while one world has it): every tick
// of a world at rest, which takes no step and commits nothing, and then the
// library is asked for nothing on either side. A receiver that says what it
// lacks has the state when its own state's canonical bytes hash as the
// sender's do. Not by its stamp and digest: those are what a world's hash has
// of a state, and its world may have gone its own way where they don't show.
//
// From a base with another state of the kind, the delta has the canonical
// bytes in pieces of PURR_RESIDENT_PIECE, section by section (the kind's
// `cuts`), each against the base's piece in the same place of the same
// section: left out where the base has it, XOR'd with the base's where both
// sides have the base, whole where only the receiver does. The canonical
// bytes hold no pointer and are the same on every machine that has the state,
// which is what makes a piece of the base's worth comparing with; the arena's
// own pages are neither. What the reader puts together is checked against a
// hash of the whole before the library is given it.
//
// With no base, from a base with no state of the kind, and for a receiver
// that said it lacks every piece, the bytes go whole, as purr_resident_pack
// writes them: a world packed from nothing is the bytes it was.
//
// But where the receiver has the sender's assets (purr_delta_writer.assets)
// and the kind can say some of its bytes by them (`shorten`), they go that way
// wherever it's fewer bytes than going whole or in pieces would be.
//
// For a receiver that says what it lacks, the list it answers has the hash of
// the state's canonical bytes, then each section's size and each piece's hash
// (purr_resident_hash_pages). It answers the first alone when its base has
// the state, and each of them when it hasn't (purr_resident_need_pages):
// either way at the cost of its base's canonical bytes, one call of its
// library's, where being sent the state costs it the library's unpacking.
//
// The canonical bytes of the two states asked for last are kept, with their
// page tables, until others are asked for or a state is packed whole: the
// state a list was made of is the one the delta is made of next, and a delta's
// base is the last delta's state or its base again. So a delta costs one call
// of the library's at the most where the base's bytes are kept, as packing
// whole does.
void purr_resident_pack_delta(const purr_resident *r, const purr_resident *base, purr_delta_writer *d);
// Into `r`, which holds nothing (a world being unpacked). False at anything
// that isn't a delta of that base.
bool purr_resident_unpack_delta(purr_resident *r, const purr_resident *base, purr_delta_reader *d);
void purr_resident_hash_pages(const purr_resident *r, purr_writer *w);
void purr_resident_need_pages(const purr_resident *base, purr_needs *n);

// For measuring what PURR_RESIDENT_PIECE should be: of the canonical bytes of
// `r` cut in pieces of `piece` bytes, how many pieces there are, and how many
// of them, and of their bytes, aren't `base`'s in the same place of the same
// section.
void purr_resident_pieces(const purr_resident *r, const purr_resident *base, uint32_t piece, uint32_t *pieces,
                          uint32_t *differ, uint64_t *bytes);
