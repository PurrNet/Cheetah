#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/color.h"
#include "purr/grid.h"
#include "purr/list.h"
#include "purr/map.h"
#include "purr/mesh.h"
#include "purr/text.h"

// The pack: a game's assets as the values `asset` declarations resolve to,
// built once (by purrc, or by purr under purr run) and loaded as the game
// starts. Text, bytes, grids of colors, meshes, and lists and maps of those,
// laid out as the heap lays them out, in one read-only region every world can
// name.
//
// Where the region is: the top half of the scratch area's offsets, from
// PURR_PACK_BASE on (purr/text.h), so a handle into it is a scratch handle
// (PURR_IN_SCRATCH) that reads through purr_scratch_at like any other, with
// no code of its own on the paths that read text, lists and maps; grids read
// their chunks the same way where their handle says the scratch area (see
// purr_grid_chunk_at). No world holds the region, so nothing copies, hashes
// or sends it, and the checker refuses every write, so the runtime never sees
// one. Each thread finds the region the first time it runs code after a load
// (purr_pack_use, which generated code calls where it sets the thread's
// heaps). Its offsets are 64 bits, in the file as in handles, so a pack holds
// what memory does.
//
// The file: a header, a table of the declarations by name (a SHA-256 of the
// qualified name, so a build and a pack of different times still meet, and
// a stale one is found by its kind), and the region.

#define PURR_PACK_MAGIC "PURRPACK"
#define PURR_PACK_VERSION 6u

// What a name's entry is: the kind the declaration's type resolves to. The numbers left out (6 to 10 and 17 to
// 19) were kinds a pack has no more.
enum {
    // string: a text's block (purr_pack_string), its bytes with a NUL after them; `extra` is its characters
    PURR_PACK_TEXT = 1,
    // List<byte>: a file's bytes as a list's block (purr_pack_bytes), which text of the same file reads too
    // where each of its bytes is a character
    PURR_PACK_BYTES = 2,
    PURR_PACK_GRID = 3,  // Grid2<Color>: a directory and its chunks
    PURR_PACK_LIST = 4,  // List<T> of a glob: a block of handles; `extra` is the elements' kind
    PURR_PACK_MAP = 5,   // Map<string, T> of a glob: its entries and its index (purr_map); `extra` is its live count
    // Mesh<V>: its vertices' block, a list's, of the game's vertex struct as the build that packed it lays one
    // out (purr_pack_mesh); `size` is its indices' block's offset, a list of ints. `extra`, for this kind and
    // the two after it, is its vertices' layout: a number the build made of the vertex struct, its fields' names,
    // types and places and their defaults, which the build that reads the pack asks for (purr_pack_find_mesh)
    PURR_PACK_MESH = 11,
    // List<Mesh<V>> of a glob: a block of its meshes, each its vertices' handle then its indices'
    // (purr_mesh_lists, which is the same bytes on every platform); `size` is how many
    PURR_PACK_MESH_LIST = 12,
    // Map<string, Mesh<V>> of a glob: its entries' block, each a key and a mesh's two handles, all live; `size`
    // is its index block's offset, as PURR_PACK_MAP's
    PURR_PACK_MESHES = 13,
    // SkinnedMesh<V>: a one-element block of purr_skinned_lists. Its immutable
    // model bytes and typed geometry are separate list blocks; `size` is 1.
    // All three kinds use `extra` for the same vertex layout as Mesh<V>.
    PURR_PACK_SKINNED = 14,
    PURR_PACK_SKINNEDS = 15, // List<SkinnedMesh<V>>: three handles per element; `size` is its count
    PURR_PACK_SKINNED_MAP = 16, // Map<string, SkinnedMesh<V>>: live, key, three handles; `size` is its index offset
};

// The hidden portable model bytes followed by ordinary typed geometry lists.
// These handles have the same layout in generated structs on every platform.
typedef struct purr_skinned_lists {
    purr_list data, vertices, indices;
} purr_skinned_lists;

typedef struct purr_pack_entry {
    uint8_t name[32]; // SHA-256 of the declaration's qualified name
    uint32_t kind;    // PURR_PACK_*
    uint32_t extra;   // By kind, above (a map's: its live count)
    uint64_t offset;  // Its block in the region (a map's: its entries' block)
    uint64_t size;    // The block's bytes after its header (a map's: its index block's offset)
} purr_pack_entry;

// The file's header, before the entries and the region.
typedef struct purr_pack_header {
    char magic[8];
    uint32_t version;
    uint32_t entries;
    // Where the region starts in the file: after the entries, 16-byte aligned. A big pack's has unused zero bytes
    // before it, as its builder made the region in place (purr_pack_end)
    uint64_t region_at;
    uint64_t region_size;
    // The pack's identity (purr_pack_digest): of the whole file with these 32 bytes zero, as purr_pack_digest_of
    // hashes it, worked out once by the build that wrote it (purr_pack_end), so a game that loads it doesn't hash
    // it again. Two packs with the same digest and size are the same bytes: purrc leaves a file that has them alone.
    uint8_t digest[32];
    uint32_t reserved[2];
} purr_pack_header;

// ---------------------------------------------------------------------------
// Building one

typedef struct purr_pack_shared {
    uint8_t content[32];
    uint32_t kind, extra;
    uint64_t offset, size;
} purr_pack_shared;

// Runs work(context, i) for each i below `count`, on as many threads as it likes: a tool's own (purrc's)
typedef void (*purr_pack_each)(uint32_t count, void (*work)(void *context, uint32_t i), void *context);

typedef struct purr_pack_builder {
    uint8_t *region; // The blocks so far, `size` bytes of `room`: inside `base`, after `front` bytes kept for the file's header and entries
    uint64_t size, room;
    uint8_t *base;
    uint64_t front;
    purr_pack_each each; // What hashes the file's pieces at once (purr_pack_end), or NULL: one after another
    // Blocks by their content's hash and their kind: a file in the pack once for each kind of block it's read
    // as, however many name it
    purr_pack_shared *shared;
    uint32_t shared_count, shared_room;
    purr_pack_entry *entries;
    uint32_t entry_count, entry_room;
} purr_pack_builder;

// A block of `size` bytes with a NUL after them, shared by `content` (its
// SHA-256): its offset. *chars gets how many UTF-8 characters they are. It's
// a list's block, of as many bytes: what a List<byte> reads, and never text
// whose characters aren't a byte each, as a text's block says its characters
// where a list's says its room (purr_pack_string is for text).
uint64_t purr_pack_bytes(purr_pack_builder *b, const uint8_t content[32], const void *data, uint32_t size, uint32_t *chars);

// A list's block of `count` elements of `element` bytes each, side by side,
// shared by `content` (which should cover the element size as well as the
// bytes): its offset, which a purr_list of those elements reads. What a
// constant list that build code made is in the pack (purrc's build code).
uint64_t purr_pack_values(purr_pack_builder *b, const uint8_t content[32], const void *data, uint32_t element, uint32_t count);

// Text of `size` bytes of UTF-8, with a NUL after them, shared by `content`:
// its block's offset, which a purr_text reads as any text's (its header says
// its bytes and its characters), alone or as an element, a key or a value of
// a list or a map. *chars gets its characters. Where each byte is a character
// it's the block purr_pack_bytes gives the same content, which says the same
// of it; otherwise a block of its own, so a file read as text and as bytes is
// then in the pack as each.
uint64_t purr_pack_string(purr_pack_builder *b, const uint8_t content[32], const void *data, uint32_t size, uint32_t *chars);

// A grid of `width` by `height` colors, as a Grid2<Color> of `shape` is laid
// out (its directory, then the chunks that have a color in them), shared by
// `content`: its directory's offset. Its header says what's in the grid
// (purr_pack_grid_version): the content's first bytes do.
uint64_t purr_pack_grid(purr_pack_builder *b, const uint8_t content[32], int32_t width, int32_t height, const purr_color *pixels,
                        const purr_grid_shape *shape);

// A mesh: `count` vertices of `vertex` bytes each, as the game's vertex
// struct lays one out, and `index_count` ints, three a triangle. Two blocks,
// each a list's, which code reads as it reads any list: offsets[0] is the
// vertices' and offsets[1] the indices'. Shared by `content`, the SHA-256 of
// what's in both (so of the file and of how the struct lays it out).
//
// Each block says what's in it after its elements, where a list's header has
// no word to spare: its header's `next`, which only a heap's free blocks use,
// is how far from the block's start that is, and there are 8 bytes of version
// (`content`'s, never 0), then an element's bytes. Whatever shows a mesh of
// the pack's tells it by those (purr_pack_list_version), with none of its
// elements read.
void purr_pack_mesh(purr_pack_builder *b, const uint8_t content[32], const void *vertices, uint32_t vertex, uint32_t count,
                    const uint32_t *indices, uint32_t index_count, uint64_t offsets[2]);

// The same, with the mesh's levels of detail (a mesh marked [LOD]: see
// purr_mesh_levels), or NULL for none: a block of their own, which the
// indices' block names in the word after its element's bytes (1 + where the
// block is, or 0 for a mesh with none). `content` is
// then of the levels too, so the same file with and without them is two
// meshes. The lists code reads are the full mesh's either way.
void purr_pack_mesh_levels(purr_pack_builder *b, const uint8_t content[32], const void *vertices, uint32_t vertex, uint32_t count,
                           const uint32_t *indices, uint32_t index_count, const purr_mesh_levels *levels, uint64_t offsets[2]);

// A list of `count` meshes, whose `offsets` are two each (purr_pack_mesh's):
// its block's offset. Not shared: a declaration's own.
uint64_t purr_pack_mesh_list(purr_pack_builder *b, const uint64_t *offsets, uint32_t count);

// A map from text to meshes: `keys` are offsets of text blocks, and
// `offsets` two a mesh. Its entries' block, with its index's in *index, as
// purr_pack_map's.
uint64_t purr_pack_mesh_map(purr_pack_builder *b, const uint64_t *keys, const uint64_t *offsets, uint32_t count, uint64_t *index);

// Three offsets per model: bytes (purr_pack_bytes), vertices and indices
// (purr_pack_mesh). A singleton uses this builder with count 1 too.
uint64_t purr_pack_skinned_list(purr_pack_builder *b, const uint64_t *offsets, uint32_t count);
uint64_t purr_pack_skinned_map(purr_pack_builder *b, const uint64_t *keys, const uint64_t *offsets, uint32_t count, uint64_t *index);

// A list of `count` handles (offsets of blocks in this pack, which it tags):
// its block's offset. Not shared: a declaration's own.
uint64_t purr_pack_list(purr_pack_builder *b, const uint64_t *offsets, uint32_t count);

// A map from text to values: `keys` are offsets of text blocks
// (purr_pack_string), `values` of the values' blocks. Its entries' block,
// with its index's block in *index. The keys are hashed as
// purr_map_hash_bytes does, so the game's own lookups find them.
uint64_t purr_pack_map(purr_pack_builder *b, const uint64_t *keys, const uint64_t *values, uint32_t count, uint64_t *index);

// Names a block: the declaration `qualified` (like "Game.hero") of `kind` is
// the block at `offset`.
void purr_pack_name(purr_pack_builder *b, const char *qualified, uint32_t kind, uint64_t offset, uint64_t size, uint32_t extra);

// The pack as a file's bytes (to free()), and its size. The builder is freed.
uint8_t *purr_pack_end(purr_pack_builder *b, size_t *size);

// Room for a region of `bytes` before the first block, for a builder that knows about how big its pack will be
// (the one it made last time): a region that grows is copied as it does.
void purr_pack_reserve(purr_pack_builder *b, uint64_t bytes);

// A pack file's digest: the SHA-256 of the SHA-256s of its pieces, PURR_PACK_DIGEST_PIECE bytes each (the last
// one what's left), with the header's digest zero in `bytes`. Pieces, so a gigabyte's are hashed at once (`each`,
// or NULL for one after another), which the file's own SHA-256 can't be.
#define PURR_PACK_DIGEST_PIECE (4u << 20)
void purr_pack_digest_of(const uint8_t *bytes, uint64_t size, purr_pack_each each, uint8_t digest[32]);

// ---------------------------------------------------------------------------
// A pack compressed
//
// What a build ships where a smaller file is worth a pass over it: the pack file's bytes in pieces of
// PURR_PACK_PIECE (the last one what's left), each compressed alone as an LZ4 block (the format lz4's own tools
// read and write, by the engine's own code), or kept as it is where that's no smaller. The file is a
// purr_pack_compressed_header, then a uint32_t for each piece, the bytes it takes in the file (as many as the piece
// has for one kept as it is), then the pieces. purr_pack_load reads either file, and the pack it loads is the same
// one, with the same digest: nothing that reads a loaded pack can tell which it came from.

#define PURR_PACK_COMPRESSED_MAGIC "PURRPKLZ"
#define PURR_PACK_COMPRESSED_VERSION 1u
#define PURR_PACK_PIECE (4u << 20)

typedef struct purr_pack_compressed_header {
    char magic[8];
    uint32_t version;
    uint32_t pieces;
    uint64_t size; // The pack file's bytes
} purr_pack_compressed_header;

// A pack file's bytes compressed (to free()), and how many they are. The pieces are compressed at once (`each`, or
// NULL for one after another), to the same bytes either way.
uint8_t *purr_pack_compress(const uint8_t *bytes, size_t size, purr_pack_each each, size_t *compressed);

// The pack file a compressed one holds (to free()), and its size: NULL for bytes that aren't a whole compressed
// pack. For tools and tests; loading one makes no such copy.
uint8_t *purr_pack_expand(const uint8_t *bytes, size_t size, size_t *pack_size);

// ---------------------------------------------------------------------------
// Loading one

// Loads a pack: its region into memory of its own, which handles then reach,
// in place of the one loaded before. False for bytes that aren't a pack, with
// the one before still loaded. The bytes themselves aren't kept. A compressed
// pack's pieces are read straight into that memory.
bool purr_pack_load(const uint8_t *bytes, size_t size);

// For whoever read a pack's file into memory of its own, to have it loaded where it is: a big game's pack is
// gigabytes, which loading otherwise copies while the reader keeps its own. purr_pack_give offers `bytes` (malloc'd,
// `size` of the file's in `room` allocated), and the next purr_pack_load of exactly those bytes and that size takes
// them as the loaded pack's memory, to free when it's let go of, where they're a whole pack that isn't compressed
// and the room holds what loading lays out after the file's region; any other load forgets the offer.
// purr_pack_given says whether the loaded pack is in `bytes`, which are then no longer the caller's. The same
// thread offers and loads.
void purr_pack_give(uint8_t *bytes, size_t size, size_t room);
bool purr_pack_given(const uint8_t *bytes);

// Lets go of the loaded pack: before a game's library is unloaded.
void purr_pack_unload(void);
// Exact source-pack identity for negotiating asset-relative state transfers.
// Zero with no loaded pack. The build that wrote the pack worked it out
// (purr_pack_header.digest); loading copies it, and no tick asks for it.
void purr_pack_digest(uint8_t digest[32]);

// The entry a declaration's name has in the loaded pack, of `kind`, or NULL:
// for a pack from another build of the game, or none loaded.
const purr_pack_entry *purr_pack_find(const char *qualified, uint32_t kind);
// The loaded pack's entries, one after another: NULL past the last
const purr_pack_entry *purr_pack_entry_at(uint32_t i);
// The same lookup with the declaration's existing SHA-256 ID. Generated
// releases use this so readable asset names need not ship in their code.
// NULL, an unknown ID or a different kind gives NULL.
const purr_pack_entry *purr_pack_find_id(const uint8_t name[32], uint32_t kind);

// What an entry resolves to, as the value the game reads: a handle (a tagged
// offset, for a grid's or a list's `at`, or a text's), a purr_str, or a map.
purr_handle purr_pack_handle(const purr_pack_entry *e);
purr_str purr_pack_text(const purr_pack_entry *e);
purr_map purr_pack_map_of(const purr_pack_entry *e);

// The entry a Mesh declaration's name has in the loaded pack, of `kind`
// (PURR_PACK_MESH, _MESH_LIST or _MESHES), whose vertices are laid out as
// `layout` says: NULL for none, and for one of another layout, which a pack
// another build made has where the vertex struct changed since. So code never
// reads vertices as a struct they weren't packed as.
const purr_pack_entry *purr_pack_find_mesh(const char *qualified, uint32_t kind, uint32_t layout);
const purr_pack_entry *purr_pack_find_mesh_id(const uint8_t name[32], uint32_t kind, uint32_t layout);

// A mesh's entry as the value the game reads: its two lists, where both
// blocks are whole in the pack and its vertices are `vertex` bytes each, which
// is what the code that reads them takes them to be. An empty mesh otherwise,
// and for no entry.
purr_mesh_lists purr_pack_mesh_of(const purr_pack_entry *e, uint32_t vertex);

// A map of meshes' entry as the value the game reads (PURR_PACK_MESHES): an empty map for no entry.
purr_map purr_pack_mesh_map_of(const purr_pack_entry *e);

// The vertices of an entry's mesh number `k` (a Mesh alone has one, number 0;
// a list's are in its order, a map's in its entries'), to write: generated
// code gives the fields no file fills their defaults with it, after each
// load, before anything reads the pack. *count gets how many there are. NULL
// past the entry's last mesh; a mesh whose vertices aren't `vertex` bytes each
// has none (*count is 0, and what's returned isn't NULL). `e` is an entry of
// the loaded pack's.
void *purr_pack_mesh_open(const purr_pack_entry *e, uint32_t k, uint32_t vertex, uint32_t *count);

// After filling defaults through purr_pack_mesh_open or purr_pack_skinned_open,
// refresh that block's stored version from its final vertex bytes before anything
// reads it; unchanged values keep the same version, including in shared mesh blocks.
void purr_pack_mesh_updated(void *vertices, uint32_t vertex);

// Skinned equivalents: invalid model bytes or geometry give three empty
// lists. Loading checks the complete blob and matching geometry counts.
// Maps and default-field writes follow the Mesh contracts above.
purr_skinned_lists purr_pack_skinned_of(const purr_pack_entry *e, uint32_t vertex);
purr_map purr_pack_skinned_map_of(const purr_pack_entry *e);
void *purr_pack_skinned_open(const purr_pack_entry *e, uint32_t k, uint32_t vertex, uint32_t *count);

// Check a raw pack (never a compressed one) before loading it: this declaration's models must have
// the build's layout, count and content SHA-256s, in source order. Singleton
// and list hashes cover canonical bytes; map hashes cover key bytes followed
// by canonical bytes, so changing a gameplay lookup key changes its identity.
// Nothing changes the loaded pack, so rejection preserves its old assets.
bool purr_pack_skinned_content(const uint8_t *bytes, size_t size, const char *qualified, uint32_t kind, uint32_t layout,
                               const uint8_t *hashes, uint32_t count);

// What's in a list of the pack's whose block says (a mesh's vertices or its
// indices, purr_pack_mesh), with none of its elements read: false for any
// other list, and for one whose elements aren't `element` bytes each.
bool purr_pack_list_version(purr_list list, uint32_t element, uint64_t *version);

// The levels of detail of the mesh whose indices `indices` is (a list of the
// pack's, of a mesh built with purr_pack_mesh_levels): false for any other
// list, for a mesh with none, and for a block that isn't whole. Their
// indices are the pack's own, for as long as it's loaded, and are whatever
// the file has: an index past the mesh's vertices is the reader's to leave
// out, as it is in the mesh's own list.
bool purr_pack_list_levels(purr_list indices, purr_mesh_levels *levels);

// True only for immutable canonical model bytes that passed complete
// skinned-record validation in the currently loaded pack.
// The version is the hash of those exact bytes, computed once at load. Other
// byte lists, including owned copies and decoded values, are not registered.
// Replacement/unload discard this provenance, as do geometry-default writes
// whose storage overlaps a model's header or bytes in a forged pack.
bool purr_pack_skinned_version(purr_list data, uint64_t *version);

// The same current proof, with a nonzero process-local identity unique to this
// validated block and load. Unlike the content hash, identity proves that the
// bytes have not changed while this proof remains current. Reload/replacement
// creates new identities even for equal bytes; overlapping writes invalidate
// them. Optional outputs are left unchanged on failure. No identity is stored
// in a pack, game state or snapshot.
bool purr_pack_skinned_proof(purr_list data, uint64_t *identity, uint64_t *version);

// The same current proof, plus whether every channel's first key time is
// nonnegative (including negative zero). False in the optional output means
// sampling still checks the selected clip's channels, not that the model is
// invalid. The output is unchanged when no current proof exists.
bool purr_pack_skinned_sample_proof(purr_list data, bool *nonnegative_first_times);

// Changes whenever a byte of the loaded pack could have: each load, unload
// and geometry-default write. A block within the file's bytes
// (purr_pack_span) holds the same bytes for as long as this is the
// same, so runtime caches of what was read from it key on both.
uint64_t purr_pack_generation(void);

// Maps the loaded region into this thread's scratch slots, if it hasn't since
// the last load: generated code calls it wherever it sets the thread's heaps
// (purr_text_use), so every thread that runs Purr code reads the pack.
void purr_pack_use(void);

// What's in a grid of the pack, with none of its cells read: from its
// directory's block header, where the builder put it. 0 for a handle that's
// no place in the loaded pack.
uint64_t purr_pack_grid_version(purr_grid g);

// `bytes` bytes of the loaded region at a scratch offset (a handle's
// purr_handle_offset), where they're all in it: NULL otherwise, as for a
// handle kept from a pack that's gone.
const uint8_t *purr_pack_span(uint64_t offset, uint64_t bytes);

// The bytes of the loaded region, from PURR_PACK_BASE on: 0 for none.
extern uint64_t purr_pack_region_size;
