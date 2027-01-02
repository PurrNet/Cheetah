#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/heap.h"
#include "purr/text.h"

// Purr's `List<T>`: a list of values, as a value. Generated code calls the
// functions below with each element's size, and handles the text in elements
// itself (see purr/text.h).
//
// A purr_list is where its elements are: a block in a world's heap, or in the
// scratch area. As with text, generated code says where the list is with
// `where` (see purr/text.h): a list that's part of a world (a component's
// field, a singleton's, the command queue's) has its own block in that
// world's heap, and any other list has one in the scratch area. A list is
// a value: taking one out of a field or variable copies it logically.
// Immutable asset payloads may stay shared until purr_list_prepare before
// writable element access. Other lists retain their ordinary copying path.
//
// Nothing fails: past the end, reads find nothing and writes do nothing. A
// world's lists grow with its heap, and a list in the scratch area with the
// area, which adds pieces as it needs (see purr/text.h); only running out of
// memory ends the program.
//
// A list's block starts with a header: the count in `a`, and the capacity in
// `b`. The elements follow it, side by side, unless the list is a world's and
// they take more than a page: then they're in chunks, heap blocks of a page
// each, and the list's block lists where each chunk is, `b` saying how many
// there are (with PURR_LIST_CHUNKED). A world and its snapshots share pages
// until one of them changes one (see purr/page.h), and hashes cover each page
// on its own, so changing an element of a big list copies and hashes its
// chunk, not the whole list. Growing adds chunks, without moving elements.

typedef struct purr_list {
    purr_handle at; // 0: empty. Otherwise its block's offset, and where in the top two bits
} purr_list;

// Bytes of elements in a chunk: a heap block of a page, less its header.
#define PURR_LIST_CHUNK ((1u << PURR_HEAP_PAGE_SHIFT) - (uint32_t)sizeof(purr_block))
// In a list's header's `b`: the elements are in chunks, as many as the rest says.
#define PURR_LIST_CHUNKED 0x80000000u
// Immutable asset descriptor: count in a, SHA-256 after the block header.
#define PURR_LIST_ASSET 0x40000000u
const void *purr_list_asset_at(purr_list l, int32_t i, uint32_t size);
// Whether the list is an asset's, the pack's or a descriptor a world holds (elements of `element` bytes), and then its
// content ID into `id`: the same 32 bytes on every machine for the same elements, so C that keeps what a list held
// can keep its ID instead of its elements. False, and `id` untouched, for a list of its own (a world's or the
// scratch area's), which says nothing of its bytes but by reading them.
bool purr_list_asset_id(purr_list l, uint32_t element, uint8_t id[32]);
// Which of the pack's assets a list is, for another machine with the same pack: its content ID, how many elements of
// how many bytes, and where it is in the pack's region. False for a list that isn't one of the loaded pack's.
typedef struct purr_list_asset {
    uint8_t id[32];
    uint64_t at;
    uint32_t count, element;
} purr_list_asset;
bool purr_list_asset_of(purr_list l, uint32_t element, purr_list_asset *asset);
// ...and that list, as the pack loaded here has it: found where it says, or by its content in a pack laid out another
// way. An empty list where the pack has nothing like it, whatever the four say.
purr_list purr_list_of_asset(const purr_list_asset *asset);
// Before writable access, make borrowed asset storage this value's own. Most
// lists are a world's own or the scratch area's already, which is told here,
// inline, from the list's block: only an asset's or the pack's goes further
// (purr_list_prepare_borrowed).
void purr_list_prepare_borrowed(purr_list *l, uint32_t size, uint32_t where);
static inline void purr_list_prepare(purr_list *l, const uint32_t size, const uint32_t where)
{
    if (!l || !l->at) return;
    if (purr_handle_where(l->at) == PURR_IN_SCRATCH) {
        if (!purr_pack_holds(l->at)) return;
    } else {
        const purr_block *b = purr_block_at(l->at);
        if (!b || b->b != PURR_LIST_ASSET) return;
    }
    purr_list_prepare_borrowed(l, size, where);
}

// Reading and writing elements is inline, as code does it for every element
// it touches.

// Whether two places are one, or one a part of the other: a function handed a thing by two names tells by it
static inline bool purr_places_meet(const void *a, const size_t a_size, const void *b, const size_t b_size)
{
    return (uintptr_t)a < (uintptr_t)b + b_size && (uintptr_t)b < (uintptr_t)a + a_size;
}

static inline int32_t purr_list_count(const purr_list l)
{
    const purr_block *b = purr_block_at(l.at);
    return b ? (int32_t)b->a : 0;
}

// Element `i` of a list in chunks: its chunk (a heap offset: the list's
// block lists them, 8 bytes each), and where in its chunk it is.
static inline uint64_t purr_list_chunk(const purr_block *b, const uint32_t i, const uint32_t size, uint32_t *place)
{
    const uint32_t per = PURR_LIST_CHUNK / size;
    *place = i % per * size;
    return ((const uint64_t *)(const void *)(b + 1))[i / per];
}

// The element at `i`, or NULL past the end. purr_list_at is to read it, and
// purr_list_at_mut to change it in place (a world's page is made its own,
// apart from its snapshots: see purr/page.h). It moves when a list with its
// elements side by side grows; one in chunks keeps them where they are.
//
// A world's list is found through its heap's page table, which other threads
// may be reading meanwhile (see purr/heap.h), once for its block and its
// chunk alike. A chunk is a page of its own, so its elements start right
// after the header at the page's start.
static inline void *purr_list_at(const purr_list l, const int32_t i, const uint32_t size)
{
    if (!l.at) return NULL;
    const uint64_t offset = purr_handle_offset(l.at);
    if (purr_handle_where(l.at) == PURR_IN_SCRATCH) {
        purr_block *b = (purr_block *)(uintptr_t)purr_scratch_at(offset);
        return i >= 0 && (uint32_t)i < b->a ? (char *)(b + 1) + (size_t)i * size : NULL;
    }
    const purr_heap *heap = purr_heap_read(purr_handle_where(l.at));
    if (!heap) return NULL;
    purr_page *const *pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
    const purr_page *p = __atomic_load_n(&pages[offset >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    purr_block *b = (purr_block *)(uintptr_t)((const uint8_t *)purr_page_data(p) + (size_t)(offset - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)));
    if (i < 0 || (uint32_t)i >= b->a) return NULL;
    if (b->b == PURR_LIST_ASSET) return (void *)(uintptr_t)purr_list_asset_at(l, i, size);
    if (!(b->b & PURR_LIST_CHUNKED)) return (char *)(b + 1) + (size_t)i * size;
    uint32_t place;
    const uint64_t chunk = purr_list_chunk(b, (uint32_t)i, size, &place);
    const purr_page *c = __atomic_load_n(&pages[chunk >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    return (char *)purr_page_data(c) + sizeof(purr_block) + place;
}

// A list found once, to read many of its elements at random, as a map's
// lookup does with its index and entries: what purr_list_at finds again for
// every element (the heap, its page table, the list's block) found the once,
// and the first PURR_LIST_VIEW_CHUNKS chunks' elements each found the first
// time one of theirs is read. purr_list_view_find makes one for code that
// reads a while and lets it go, as a lookup does; purr_list_view_hold keeps
// one across code that may change the list meanwhile, as generated code keeps
// a map's for a whole function (purr_map_view): it finds the list again only
// when what it found may have changed.
//
// What it found holds while the list is the same (its purr_list.at), its
// heap hasn't moved or released a block or copied a page since
// (purr_heap.moves), and its count is what it was: elements added or removed
// in place change the count; growing a block or a list's chunks, or a page
// made a world's own to be changed, moves the heap. A view found in a page
// table that's since been replaced is still read rightly till the heap
// settles, after the code (see purr/heap.h). A view of a list in the scratch
// area is of the place, which is the list's as long as the list has it.
#define PURR_LIST_VIEW_CHUNKS 32u

typedef struct purr_list_view {
    const uint8_t *elements;   // Side by side from here; NULL in chunks or when there are none to read
    const uint64_t *directory; // In chunks: each chunk's heap offset
    purr_page *const *pages;   // ...in this page table
    uint32_t count;            // Elements to read: 0 for none
    purr_handle at;            // The list (its purr_list.at), 0 for none
    const purr_heap *heap;     // ...in this heap, NULL in the scratch area
    uint32_t moves;            // ...whose moves were these
    uint32_t known;            // Which of the first chunks `chunk` has found, a bit each
    const purr_block *header;  // The list's block, whose count says it still holds; NULL with none
    bool borrowed;             // An asset's elements or the pack's: made this value's own before it's written (purr_list_prepare)
    const uint8_t *chunk[PURR_LIST_VIEW_CHUNKS]; // Each chunk's first element, where `known` says
} purr_list_view;

static inline void purr_list_view_find(purr_list_view *v, const purr_list l, const uint32_t size)
{
    v->elements = NULL;
    v->directory = NULL;
    v->pages = NULL;
    v->count = 0u;
    v->at = l.at;
    v->heap = NULL;
    v->moves = 0u;
    v->known = 0u;
    v->header = NULL;
    v->borrowed = false;
    if (!l.at) return;
    const uint64_t offset = purr_handle_offset(l.at);
    if (purr_handle_where(l.at) == PURR_IN_SCRATCH) {
        const purr_block *b = (const purr_block *)(uintptr_t)purr_scratch_at(offset);
        v->elements = (const uint8_t *)(b + 1);
        v->count = b->a;
        v->header = b;
        v->borrowed = purr_pack_holds(l.at);
        return;
    }
    const purr_heap *heap = purr_heap_read(purr_handle_where(l.at));
    if (!heap) {
        v->at = 0u; // Nothing to hold
        return;
    }
    v->heap = heap;
    v->moves = __atomic_load_n(&heap->moves, __ATOMIC_RELAXED);
    purr_page *const *pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
    const purr_page *p = __atomic_load_n(&pages[offset >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    const purr_block *b = (const purr_block *)(uintptr_t)((const uint8_t *)purr_page_data(p) + (size_t)(offset - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)));
    v->header = b;
    if (b->b == PURR_LIST_ASSET) { // The asset's bytes, where they're the right shape (as purr_list_asset_at)
        v->elements = (const uint8_t *)purr_list_asset_at(l, 0, size);
        v->count = v->elements ? b->a : 0u;
        v->borrowed = true;
        return;
    }
    v->count = b->a;
    if (b->b & PURR_LIST_CHUNKED) {
        v->directory = (const uint64_t *)(const void *)(b + 1);
        v->pages = pages;
    } else {
        v->elements = (const uint8_t *)(b + 1);
    }
}

// Whether a view found of `l` still holds.
static inline __attribute__((always_inline)) bool purr_list_view_holds(const purr_list_view *v, const purr_list l)
{
    if (v->at != l.at || !v->at) return false;
    if (v->heap && __atomic_load_n(&v->heap->moves, __ATOMIC_RELAXED) != v->moves) return false;
    // An asset's count is its descriptor's, which never changes; any other's is in its block
    return (v->borrowed && v->heap) || v->header->a == v->count;
}

// A view of `l`, found again only if the one `v` has doesn't still hold.
static inline __attribute__((always_inline)) void purr_list_view_hold(purr_list_view *v, const purr_list l, const uint32_t size)
{
    if (!purr_list_view_holds(v, l)) purr_list_view_find(v, l, size);
}

// Element `i` of a view, as purr_list_at would have it: NULL past the end.
static inline __attribute__((always_inline)) const void *purr_list_view_at(purr_list_view *v, const uint32_t i, const uint32_t size)
{
    if (i >= v->count) return NULL;
    if (v->elements) return v->elements + (size_t)i * size;
    const uint32_t per = PURR_LIST_CHUNK / size;
    const uint32_t n = i / per;
    const size_t place = sizeof(purr_block) + (size_t)(i - n * per) * size;
    if (n < PURR_LIST_VIEW_CHUNKS) {
        if (!(v->known >> n & 1u)) {
            const uint64_t chunk = v->directory[n];
            const purr_page *c = __atomic_load_n(&v->pages[chunk >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
            v->chunk[n] = (const uint8_t *)purr_page_data(c);
            v->known |= 1u << n;
        }
        return v->chunk[n] + place;
    }
    const uint64_t chunk = v->directory[n];
    const purr_page *c = __atomic_load_n(&v->pages[chunk >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    return (const char *)purr_page_data(c) + place;
}

// How many elements from `i` on two views hold in the same memory: the rest of a chunk that is one page in
// both (a world taken as a delta shares the pages the delta left alone, purr/delta.h), or of elements side by
// side that are the same. 0 where they're apart, or `i` is past either's end. Those elements are the same
// bytes in both, read from either.
static inline uint32_t purr_list_view_shared(const purr_list_view *a, const purr_list_view *b, const uint32_t i, const uint32_t size)
{
    if (i >= a->count || i >= b->count) return 0u;
    const uint32_t most = (a->count < b->count ? a->count : b->count) - i;
    if (a->elements || b->elements) return a->elements && a->elements == b->elements ? most : 0u;
    const uint32_t per = PURR_LIST_CHUNK / size, n = i / per, left = per - (i - n * per);
    const purr_page *x = __atomic_load_n(&a->pages[a->directory[n] >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    const purr_page *y = __atomic_load_n(&b->pages[b->directory[n] >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    return x != y ? 0u : left < most ? left : most;
}

// A list a loop indexes, found once before the loop, for a loop the compiler
// has shown keeps the list's shape: nothing in it adds, removes or reassigns
// the list or what holds it, nor hands either to other code. So its count and
// where its elements are hold for the whole loop, and an element is a bounds
// check and a load away, where purr_list_cache checks that the run it found
// still holds at every element. A list in chunks finds a chunk the first time
// one of its elements is read, and makes the chunk's page the world's own the
// first time one is written, in a table of PURR_LIST_LOOP_WAYS chunks by their
// numbers, so indexes that go back and forth between a few chunks, as a mesh's
// triangle corners do, find each one once. A chunk read before it's written is
// found again as the world's own, which every later read of it then reads.
// A page made the world's own moves the heap (purr_heap.moves), which only
// ever leaves the old page to a snapshot, where it's still read rightly.
#define PURR_LIST_LOOP_WAYS 16u

typedef struct purr_list_loop {
    uint8_t *flat;              // Side by side: its elements; NULL in chunks or with none
    const uint64_t *directory;  // In chunks: each chunk's heap offset
    uint64_t block;             // Side by side, in a world: the list's block, made the world's own to write
    uint32_t count;             // Its elements, 0 for none
    uint32_t where;             // Its heap (PURR_IN_MATCH, ...), or PURR_IN_SCRATCH
    bool flat_own;              // `flat` is written where it is
    uint32_t tag[PURR_LIST_LOOP_WAYS];    // Each way's chunk number + 1, 0 for none
    bool own[PURR_LIST_LOOP_WAYS];        // ...and whether it's the world's own, to write
    uint8_t *chunk[PURR_LIST_LOOP_WAYS];  // ...and its first element
} purr_list_loop;

// The chunk for element `i` found, read or to write: its first element, or NULL
// where it can't be written (the confirmed world's).
uint8_t *purr_list_loop_chunk(purr_list_loop *v, uint32_t n, uint32_t way, bool write);
// A list side by side made the world's own, to write.
uint8_t *purr_list_loop_own(purr_list_loop *v);

// The loop's view of `l`. A loop that writes elements has prepared the list
// first (purr_list_prepare), so an asset's or the pack's elements are its own.
static inline void purr_list_loop_find(purr_list_loop *v, const purr_list l, const uint32_t size)
{
    v->flat = NULL;
    v->directory = NULL;
    v->block = 0;
    v->count = 0u;
    v->where = 0u;
    v->flat_own = false;
    if (!l.at) return;
    const uint64_t offset = purr_handle_offset(l.at);
    v->where = purr_handle_where(l.at);
    if (v->where == PURR_IN_SCRATCH) {
        purr_block *b = (purr_block *)(uintptr_t)purr_scratch_at(offset);
        v->flat = (uint8_t *)(b + 1);
        v->count = b->a;
        v->flat_own = !purr_pack_holds(l.at);
        return;
    }
    const purr_heap *heap = purr_heap_read(v->where);
    if (!heap) return;
    purr_page *const *pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
    const purr_page *p = __atomic_load_n(&pages[offset >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    const purr_block *b = (const purr_block *)(uintptr_t)((const uint8_t *)purr_page_data(p) + (size_t)(offset - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)));
    if (b->b == PURR_LIST_ASSET) { // Read where the asset has them; never written
        v->flat = (uint8_t *)(uintptr_t)purr_list_asset_at(l, 0, size);
        v->count = v->flat ? b->a : 0u;
        return;
    }
    v->count = b->a;
    if (b->b & PURR_LIST_CHUNKED) {
        v->directory = (const uint64_t *)(const void *)(b + 1);
        for (uint32_t w = 0; w < PURR_LIST_LOOP_WAYS; w++) v->tag[w] = 0u;
    } else {
        v->flat = (uint8_t *)(uintptr_t)(b + 1);
        v->block = offset;
    }
}

// Element `i`, to read: NULL past the end.
static inline const void *purr_list_loop_at(purr_list_loop *v, const int32_t i, const uint32_t size)
{
    if ((uint32_t)i >= v->count) return NULL;
    if (!v->directory) return v->flat + (size_t)(uint32_t)i * size;
    const uint32_t per = PURR_LIST_CHUNK / size;
    const uint32_t n = (uint32_t)i / per;
    const uint32_t way = n % PURR_LIST_LOOP_WAYS;
    const uint8_t *first = v->tag[way] == n + 1u ? v->chunk[way] : purr_list_loop_chunk(v, n, way, false);
    return first + (size_t)((uint32_t)i - n * per) * size;
}

// Element `i`, to write: NULL past the end, or where nothing can be written.
static inline void *purr_list_loop_at_mut(purr_list_loop *v, const int32_t i, const uint32_t size)
{
    if ((uint32_t)i >= v->count) return NULL;
    if (!v->directory) {
        uint8_t *flat = v->flat_own ? v->flat : purr_list_loop_own(v);
        return flat ? flat + (size_t)(uint32_t)i * size : NULL;
    }
    const uint32_t per = PURR_LIST_CHUNK / size;
    const uint32_t n = (uint32_t)i / per;
    const uint32_t way = n % PURR_LIST_LOOP_WAYS;
    uint8_t *first = v->tag[way] == n + 1u && v->own[way] ? v->chunk[way] : purr_list_loop_chunk(v, n, way, true);
    return first ? first + (size_t)((uint32_t)i - n * per) * size : NULL;
}

// Out-of-line cold fallbacks keep loop bodies tiny so LLVM unswitches `flat != NULL`
// and auto-vectorizes flat loops (e.g. `for (i = 0; i < n; i++) a[i] = -1;`).
static inline __attribute__((noinline, cold)) const void *purr_list_loop_at_chunked_cold(
    purr_list_loop *v, const int32_t i, const uint32_t size)
{
    const uint32_t per = PURR_LIST_CHUNK / size;
    const uint32_t n = (uint32_t)i / per;
    const uint32_t way = n % PURR_LIST_LOOP_WAYS;
    const uint8_t *first = v->tag[way] == n + 1u ? v->chunk[way] : purr_list_loop_chunk(v, n, way, false);
    return first + (size_t)((uint32_t)i - n * per) * size;
}

static inline __attribute__((noinline, cold)) void *purr_list_loop_at_mut_cold(
    purr_list_loop *v, const int32_t i, const uint32_t size)
{
    return purr_list_loop_at_mut(v, i, size);
}

// Fast paths using non-escaped local scalars hoisted before the loop (`flat`, `flat_mut`, `count`),
// so the C compiler keeps them in registers, eliminates bounds checks and vectorizes flat loops
// even though `&v` escaped to `purr_list_loop_find` / `purr_list_loop_chunk`.
static inline __attribute__((always_inline)) const void *purr_list_loop_at_flat(
    purr_list_loop *v, const uint8_t *flat, const uint32_t count, const int32_t i, const uint32_t size)
{
    if (__builtin_expect((uint32_t)i >= count, 0)) return NULL;
    if (__builtin_expect(flat != NULL, 1)) return flat + (size_t)(uint32_t)i * size;
    return purr_list_loop_at_chunked_cold(v, i, size);
}

static inline __attribute__((always_inline)) void *purr_list_loop_at_mut_flat(
    purr_list_loop *v, uint8_t *flat_mut, const uint32_t count, const int32_t i, const uint32_t size)
{
    if (__builtin_expect((uint32_t)i >= count, 0)) return NULL;
    if (__builtin_expect(flat_mut != NULL, 1)) return flat_mut + (size_t)(uint32_t)i * size;
    return purr_list_loop_at_mut_cold(v, i, size);
}

// As purr_list_at_mut, for a world's list whose header's page `p` of `heap`
// is found already, as purr_heap_block finds it: the header read from it, and
// a list side by side made the heap's own from it, the table read no more. A
// list in chunks finds its chunk's page the same way.
static inline void *purr_list_page_at_mut(purr_heap *heap, purr_page *p, const uint64_t offset, const int32_t i, const uint32_t size)
{
    const purr_block *b = (const purr_block *)(uintptr_t)((const uint8_t *)purr_page_data(p) + (size_t)(offset - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)));
    if (i < 0 || (uint32_t)i >= b->a) return NULL;
    if (b->b == PURR_LIST_ASSET) return NULL; // A value's handle must detach first.
    uint64_t at = offset;
    size_t in = (size_t)i * size;
    if (b->b & PURR_LIST_CHUNKED) {
        uint32_t place;
        at = purr_list_chunk(b, (uint32_t)i, size, &place);
        in = place;
        purr_page *const *pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
        p = __atomic_load_n(&pages[at >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    }
    return (char *)(purr_heap_write_in(heap, p, at) + 1) + in;
}

// The header's page is found once, read as purr_heap_block reads it: while a
// system's runs are on threads, another run's thread may be putting a copy of
// that page in the table (see purr_heap_write).
static inline void *purr_list_at_mut(const purr_list l, const int32_t i, const uint32_t size)
{
    if (!l.at) return NULL;
    const uint64_t offset = purr_handle_offset(l.at);
    if (purr_handle_where(l.at) == PURR_IN_SCRATCH) {
        if (purr_pack_holds(l.at)) return NULL; // Prepare the value before writing a packed asset.
        purr_block *b = (purr_block *)(uintptr_t)purr_scratch_at(offset);
        return i >= 0 && (uint32_t)i < b->a ? (char *)(b + 1) + (size_t)i * size : NULL;
    }
    purr_heap *heap = purr_heap_of(purr_handle_where(l.at));
    if (!heap) return NULL;
    purr_page *const *pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
    return purr_list_page_at_mut(heap, __atomic_load_n(&pages[offset >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE), offset, i, size);
}

// The run of elements code last read from a list, so a loop over its
// elements finds each chunk once rather than at every element: generated code
// keeps one for each list type in each function. It holds while the list's
// heap hasn't moved or released a block since (purr_heap.moves), and only for
// elements below the list's count as it is then, so whatever the code does to
// the list meanwhile, it never reads where it shouldn't. A list in the scratch
// area holds while the area hasn't let memory go (purr_scratch_moves): a
// scratch list that grows is another block, another purr_list.at.
typedef struct purr_list_cache {
    purr_handle at;           // The list (its purr_list.at), 0 for none
    uint32_t moves;           // What `moved` said when it was looked up
    const uint32_t *moved;    // Its heap's moves, or the scratch area's (purr_scratch_moves)
    const purr_heap *heap;    // ...that heap; NULL for the scratch area's
    const purr_block *header; // The list's block, whose `a` is its count
    uint32_t first;           // The run: elements from `first`, `count` of them, side by side from `elements`
    uint32_t count;
    const uint8_t *elements;
    // The run's page is the list's world's own (purr_list_cache_fill_mut made it so), so its elements are
    // written where they are, as long as the cache holds: nothing takes a page back but a snapshot, between
    // ticks, and a page copied to be another's own moves the heap
    bool writable;
    // ...and its header's page is too, and the run is the one new elements go in, `count` all it has room for
    // (purr_list_cache_add), so they're added where they are as well
    bool adds;
} purr_list_cache;

// A function's caches as it starts, holding nothing.
static inline __attribute__((always_inline)) void purr_list_caches_none(purr_list_cache *c, const uint32_t count)
{
    memset(c, 0, count * sizeof *c);
}

// The caches of a function that is called from one place, kept among its
// caller's for as long as that runs: its own `count` hold nothing until the
// place is first come to, which bit `place` of `reached` says, a cache of the
// caller's that holds no list. What a call seldom made needs costs nothing.
static inline __attribute__((always_inline)) purr_list_cache *purr_list_caches(purr_list_cache *reached, const uint32_t place,
                                                                               purr_list_cache *its, const uint32_t count)
{
    if (!(reached->moves >> place & 1u)) {
        reached->moves |= 1u << place;
        purr_list_caches_none(its, count);
    }
    return its;
}

// purr_list_at, filling the cache with the run element `i` is in.
const void *purr_list_cache_fill(purr_list_cache *c, purr_list l, int32_t i, uint32_t size);

// purr_list_at_mut, filling the cache with the run element `i` is in, writable.
void *purr_list_cache_fill_mut(purr_list_cache *c, purr_list l, int32_t i, uint32_t size);

// A list of the scratch area's own (not a pack's asset), through a cache, found
// where the code is: a function's own lists are found again at each call, and
// at each call of the small functions it hands them to. Its elements are side
// by side after its block, which stays where it is till the area goes back to
// a mark from before it (purr_scratch_moves); growing, the list is another
// block. Writable as soon as it's found: nothing prepares such a list.
static inline void *purr_list_scratch_fill(purr_list_cache *c, const purr_list l, const int32_t i, const uint32_t size)
{
    purr_block *b = (purr_block *)(void *)purr_scratch_at(purr_handle_offset(l.at));
    if ((uint32_t)i >= b->a) return NULL;
    *c = (purr_list_cache){l.at, purr_scratch_moves, &purr_scratch_moves, NULL, b, 0, b->a, (const uint8_t *)(b + 1), true, false};
    return (uint8_t *)(b + 1) + (size_t)(uint32_t)i * size;
}

static inline bool purr_list_in_scratch_own(const purr_handle at)
{
    return at && purr_handle_where(at) == PURR_IN_SCRATCH && purr_handle_offset(at) < PURR_PACK_BASE;
}

// purr_list_at, through a cache. A hit is a few loads, put wherever it's taken;
// a miss is a call (purr_list_cache_fill), so the hit stays small enough to.
static inline __attribute__((always_inline)) const void *purr_list_cached_at(purr_list_cache *c, const purr_list l, const int32_t i,
                                                                             const uint32_t size)
{
    if (__builtin_expect(c->at == l.at && c->at && (uint32_t)i - c->first < c->count && (uint32_t)i < c->header->a
                             && __atomic_load_n(c->moved, __ATOMIC_RELAXED) == c->moves,
                         1)) {
        return c->elements + (size_t)((uint32_t)i - c->first) * size;
    }
    return purr_list_cache_fill(c, l, i, size);
}

// Element `i` of the list `at` where a writable cache holds it, or NULL where
// it doesn't (then purr_list_cache_fill_mut finds it): what generated code's
// writes through a cache take inline, their miss a call of its own.
static inline __attribute__((always_inline)) void *purr_list_cache_hit_mut(const purr_list_cache *c, const purr_handle at, const int32_t i,
                                                                           const uint32_t size)
{
    if (__builtin_expect(c->writable && c->at == at && c->at && (uint32_t)i - c->first < c->count && (uint32_t)i < c->header->a
                             && __atomic_load_n(c->moved, __ATOMIC_RELAXED) == c->moves,
                         1)) {
        return (uint8_t *)(uintptr_t)c->elements + (size_t)((uint32_t)i - c->first) * size;
    }
    return NULL;
}

// purr_list_count, filling the cache with the list's first run when it has any.
int32_t purr_list_cache_count_fill(purr_list_cache *c, purr_list l, uint32_t size);

// purr_list_count, through a cache: while the cache holds the list, its count
// is its block's, read where it is, without finding the block again; what code
// does to the list meanwhile changes that count where it's read, and what moves
// the block lets the cache go. A miss is a call (purr_list_cache_count_fill).
static inline __attribute__((always_inline)) int32_t purr_list_cached_count(purr_list_cache *c, const purr_list l, const uint32_t size)
{
    if (__builtin_expect(c->at == l.at && c->at && __atomic_load_n(c->moved, __ATOMIC_RELAXED) == c->moves, 1)) return (int32_t)c->header->a;
    return purr_list_cache_count_fill(c, l, size);
}

// purr_list_at_mut, through a cache: what code writes element by element finds
// its run's page once, and writes the rest where they are.
static inline __attribute__((always_inline)) void *purr_list_cached_at_mut(purr_list_cache *c, const purr_list l, const int32_t i,
                                                                           const uint32_t size)
{
    void *hit = purr_list_cache_hit_mut(c, l.at, i, size);
    return hit ? hit : purr_list_cache_fill_mut(c, l, i, size);
}

// A world's list, read from outside, like a host reading a component: its
// count, and its element at `i` (NULL past the end).
int32_t purr_list_read_count(const purr_heaps *heaps, purr_list l);
const void *purr_list_read(const purr_heaps *heaps, purr_list l, int32_t i, uint32_t size);

// A new element at the end, zeroed, or NULL when the list is as big as one
// gets (INT32_MAX elements: its count is an int).
void *purr_list_add(purr_list *l, uint32_t size, uint32_t where);

// `more` new elements at the end, zeroed: what as many calls of purr_list_add
// leave, the list's blocks and chunks made in the same order, without a call
// for each. Stops where the list is as big as one gets.
void purr_list_add_zeros(purr_list *l, uint32_t more, uint32_t size, uint32_t where);

// A new element at `i` (clamped to the list), zeroed, the ones after it moved
// along; or NULL when the list is as big as one gets.
void *purr_list_insert(purr_list *l, int32_t i, uint32_t size, uint32_t where);

// Removes the element at `i`, moving the ones after it back. Past the end, it
// does nothing. Release its text first.
void purr_list_remove_at(purr_list *l, int32_t i, uint32_t size);

// A list of the scratch area's own, its elements side by side after its block,
// as a function's own lists are: that block, found once, or NULL for any other
// list (a world's, an asset's, the pack's, none). Nothing else holds such a
// block (purr_list_prepare leaves it as it is), so it's added to and removed
// from where it is.
static inline purr_block *purr_list_scratch_block(const purr_list l)
{
    if (!purr_list_in_scratch_own(l.at)) return NULL;
    purr_block *b = (purr_block *)(void *)purr_scratch_at(purr_handle_offset(l.at));
    return b->b == PURR_LIST_ASSET || (b->b & PURR_LIST_CHUNKED) ? NULL : b;
}

// purr_list_add, inline where it's simplest: a list of the scratch area's own,
// added to in the scratch area, with room in its block for one more. Anything
// else, growing included, goes the whole way.
static inline __attribute__((always_inline)) void *purr_list_append(purr_list *l, const uint32_t size, const uint32_t where)
{
    purr_block *b = where == PURR_IN_SCRATCH ? purr_list_scratch_block(*l) : NULL;
    if (b && b->a < b->b) {
        void *at = (uint8_t *)(b + 1) + (size_t)b->a * size;
        b->a++;
        __builtin_memset(at, 0, size);
        return at;
    }
    return purr_list_add(l, size, where);
}

// purr_list_add, filling the cache with the run the new element is in, for the ones after it.
void *purr_list_cache_add(purr_list_cache *c, purr_list *l, uint32_t size, uint32_t where);

// purr_list_add, through a cache: a loop that adds to a world's list finds its block and its chunk once, and again
// where the list grows. (What's past a world's list's count is zeros: purr_list_resize.)
static inline __attribute__((always_inline)) void *purr_list_cached_add(purr_list_cache *c, purr_list *l, const uint32_t size, const uint32_t where)
{
    if (__builtin_expect(c->adds && c->at == l->at && purr_handle_in(l->at, where) && __atomic_load_n(c->moved, __ATOMIC_RELAXED) == c->moves, 1)) {
        purr_block *b = (purr_block *)(uintptr_t)c->header;
        const uint32_t i = b->a - c->first;
        if (__builtin_expect(i < c->count, 1)) {
            b->a++;
            uint8_t *const to = (uint8_t *)(uintptr_t)c->elements + (size_t)i * size;
            if (!c->heap) __builtin_memset(to, 0, size);
            return to;
        }
    }
    return purr_list_cache_add(c, l, size, where);
}

// purr_list_remove_at on a list's block from purr_list_scratch_block, `i`
// below its count: the ones after it moved back, the freed one zeroed.
static inline __attribute__((always_inline)) void purr_list_scratch_remove(purr_block *b, const uint32_t i, const uint32_t size)
{
    uint8_t *at = (uint8_t *)(b + 1) + (size_t)i * size;
    __builtin_memmove(at, at + size, (size_t)(b->a - i - 1u) * size);
    b->a--;
    __builtin_memset((uint8_t *)(b + 1) + (size_t)b->a * size, 0, size);
}

// Removes every element. Release their text first.
void purr_list_clear(purr_list *l, uint32_t size);

// Makes the list `count` elements long (none, for a count under 0), in one
// go. New ones are zeroed. With fewer, the rest go: release their text first.
// A world's list in chunks gives back the chunks it no longer needs. A list
// that would be bigger than one gets stays as it is.
void purr_list_resize(purr_list *l, int32_t count, uint32_t size, uint32_t where);

// A copy in the scratch area: a list taken out of a field or variable.
purr_list purr_list_copy(purr_list l, uint32_t size);

// A list in the scratch area of `count` elements: [a, b, c].
purr_list purr_list_from(const void *items, int32_t count, uint32_t size);
// A list of `count` elements created directly in `where`'s heap (or scratch).
purr_list purr_list_from_in(const void *items, int32_t count, uint32_t size, uint32_t where);
// Copies `count` elements (`size` bytes each) from `l` into `dst`, zero-filling past its count.
void purr_list_copy_to(purr_list l, void *dst, uint32_t count, uint32_t size);

// Assigning: `value`'s elements, a copy if `to` is part of a world, or `value`
// itself otherwise. Release the old elements' text first, and own the new ones'
// after.
void purr_list_set(purr_list *to, purr_list value, uint32_t size, uint32_t where);

// A list just copied into a world, like a spawn's component into the command
// queue: its elements in a block of the world's own. Own their text after.
void purr_list_own(purr_list *l, uint32_t size, uint32_t where);
// Materializes `l` directly from currently-mounted heaps/scratch/packs into a
// worker's private heap `dst`, tagged as `where`, without keeping asset descriptors.
void purr_list_capture(purr_list *l, uint32_t size, purr_heaps *dst, uint32_t where);
// Mutable element pointer inside a specific `purr_heaps` (for nested worker capture).
void *purr_list_at_in(purr_heaps *heaps, purr_list l, int32_t i, uint32_t size);

// A world's list leaving it. Release its elements' text first.
void purr_list_release(purr_list *l, uint32_t where);

// Text and bytes (engine/src/text.c). purr_str_to_bytes is a List<byte> of
// the text's UTF-8, and purr_str_from_bytes the text those bytes are, a copy,
// or false when they aren't UTF-8 (purr_utf8_valid). purr_str_split is a
// List<string> of the pieces of `a` between each `separator` and the next,
// empty ones too, so joining them with the separator gives `a` back: one
// piece, the whole text, when the separator isn't in it or is empty. The
// `_kept` ones leave the empty pieces out where `empties` is false. All of
// them are in the scratch area.
purr_list purr_str_to_bytes(purr_str a);
bool purr_str_from_bytes(purr_list bytes, purr_str *text);
purr_list purr_str_split(purr_str a, purr_str separator);
purr_list purr_str_split_char(purr_str a, int32_t separator);
purr_list purr_str_split_kept(purr_str a, purr_str separator, bool empties);
purr_list purr_str_split_char_kept(purr_str a, int32_t separator, bool empties);

// Sorts the elements, stable: `before(ctx, a, b)` says whether `a` goes before
// `b` (a strict order), and elements it doesn't order keep their order. The
// elements are compared where they are, or in a copy when they're in chunks,
// which goes back once sorted. Merge sort, so the same calls in the same order
// on every machine.
void purr_list_sort(purr_list *l, uint32_t size, bool (*before)(const void *ctx, const void *a, const void *b),
                    const void *ctx);

// The same order, where `before` compares one key of each first: `key` writes an element's as a number that sorts as
// it does (purr_sort_key_*), once an element, or says false where it has no order (a NaN), and then the whole is sorted
// by `before`. With `ties`, elements of equal keys are put in `before`'s order.
void purr_list_sort_keyed(purr_list *l, uint32_t size, bool (*key)(const void *ctx, const void *a, uint64_t *key),
                          bool (*before)(const void *ctx, const void *a, const void *b), const void *ctx, bool ties);

// ...and where the key is text, in purr_str_compare's order: `key` gives an element's, which `fold` (PURR_FOLD_*) reads
// in capitals or small letters. With `down` the last comes first.
void purr_list_sort_text(purr_list *l, uint32_t size, void (*key)(const void *ctx, const void *a, purr_str *key),
                         bool (*before)(const void *ctx, const void *a, const void *b), const void *ctx, int fold, bool down,
                         bool ties);

static inline bool purr_sort_key_int(const int32_t v, uint64_t *key)
{
    *key = (uint32_t)v ^ UINT32_C(0x80000000);
    return true;
}

static inline bool purr_sort_key_long(const int64_t v, uint64_t *key)
{
    *key = (uint64_t)v ^ UINT64_C(0x8000000000000000);
    return true;
}

// A float's bits, the negative ones turned over; -0 as 0, which it equals
static inline bool purr_sort_key_float(const float v, uint64_t *key)
{
    uint32_t bits;
    const float plain = v == 0.0f ? 0.0f : v;
    memcpy(&bits, &plain, sizeof bits);
    *key = bits & UINT32_C(0x80000000) ? ~bits : bits | UINT32_C(0x80000000);
    return v == v;
}

static inline bool purr_sort_key_double(const double v, uint64_t *key)
{
    uint64_t bits;
    const double plain = v == 0.0 ? 0.0 : v;
    memcpy(&bits, &plain, sizeof bits);
    *key = bits & UINT64_C(0x8000000000000000) ? ~bits : bits | UINT64_C(0x8000000000000000);
    return v == v;
}

// For C, which takes a list as a pointer to its elements side by side (NULL
// for none): the list's own elements when they are, made its world's own when
// C `changes` them, or else a copy, which purr_list_unflatten lets go of,
// first writing it back into the list when C changes it. A copy is in memory
// of its own, as big as the list, rather than the scratch area. `copied` says
// which it was.
void *purr_list_flatten(purr_list l, uint32_t size, bool changes, bool *copied);
void purr_list_unflatten(purr_list l, void *flat, uint32_t size, bool changes, bool copied);

// ---------------------------------------------------------------------------
// A list C makes: an extern function's `out List<T>` parameter, which C gets
// as a purr_list_out. C asks for room, fills it, and says how many elements
// there are; once it returns, the caller's list is exactly those. What the
// list held before isn't passed, so nothing of it is copied for C.
//
//     int WriteImage(purr_list_out *image)
//     {
//         uint8_t *bytes = purr_list_out_room(image, 4096);
//         const uint32_t written = fill(bytes, 4096);
//         purr_list_out_count(image, written);
//         return (int)written;
//     }
//
// C that knows which elements changed can say only those, and the list keeps
// the rest: nothing of what it keeps is written, compared or hashed again,
// which is what a big list that changes a little every tick wants.
//
//     int PatchImage(purr_list_out *image)
//     {
//         purr_list_out_keep(image, 4096);             // As it was, this long
//         purr_list_out_part(image, 128, changed, 16); // ...but for these 16
//         return 4096;
//     }

// Elements C gives for part of a list that keeps the rest.
typedef struct purr_list_part {
    uint32_t first;       // The first element they go to
    uint32_t count;       // ...and how many there are
    const void *elements; // Side by side, in C's memory
} purr_list_part;

typedef struct purr_list_out {
    void *room;     // What C fills: memory of the engine's, kept for the next call
    uint32_t size;  // An element's bytes
    uint32_t asked; // The elements there's room for
    uint32_t count; // ...and how many of them the list gets
    bool keeps;     // The list keeps what it holds, is `count` long, and has `parts` written over it
    uint32_t parts_count;
    purr_list_part *parts; // Memory of the engine's too
} purr_list_out;

// Memory for `count` elements side by side, for C to fill; what's in it is
// unspecified. Asking again gives memory for the new count and the earlier
// one is no longer good, so C that finds it needs more asks again and starts
// over. NULL for no elements, and for more than a list holds (INT32_MAX).
void *purr_list_out_room(purr_list_out *out, uint32_t count);

// How many of those elements, from the first, the list has once C returns: at
// most the room last asked for. Never called: the list is empty.
void purr_list_out_count(purr_list_out *out, uint32_t count);

// The other way: the list keeps the elements it holds, and is `count` long
// once C returns. The ones past that go, and the ones it gains are zeros.
// Room asked for before is let go, as asking for room lets this go: of the
// two, what C said last stands.
void purr_list_out_keep(purr_list_out *out, uint32_t count);

// After purr_list_out_keep: the `count` elements from `first` on are the ones
// at `elements`, side by side. They're read once C has returned, so they're
// in memory that's still good then, which nothing changes meanwhile: C's own,
// not the function's variables. Parts are written in the order they're given,
// a later one over an earlier one, and what's past the list's count is left
// out.
void purr_list_out_part(purr_list_out *out, uint32_t first, const void *elements, uint32_t count);

// For generated code, around the call: begin sets `out` up for elements of
// `size` bytes, and end makes the list `l`, which is at `where`, what C said,
// and lets the room go. A world's list is written chunk by chunk and only
// where its bytes differ, so a chunk that comes out the same stays shared
// with the world's snapshots and isn't hashed again; the chunks past the new
// count go back to the heap. A list that keeps what it holds has only its
// parts compared, each with the elements it goes over.
void purr_list_out_begin(purr_list_out *out, uint32_t size);
void purr_list_out_end(purr_list_out *out, purr_list *l, uint32_t where);

// ---------------------------------------------------------------------------
// Parallel loops over a list's elements, by index: `parallel (var i in items)`
// and `parallel (var i in items by 2 offset o)`.
// Their steps run at once, on threads (purr_parallel_for): each reads the list
// as the loop found it, and writes only its own element or block, into its
// task's copy of its blocks' elements. The loop's end puts what changed into
// the list, chunk by chunk, so the result is the same however the steps were
// shared out, and a chunk nothing changed stays as it was. A block that would
// go past the list's end is left out.

typedef struct purr_par_list {
    purr_list *list;
    uint32_t size;      // An element's bytes
    int32_t block;      // Each step's block, in elements
    int32_t offset;     // Where the blocks start
    int32_t lo, hi;     // Blocks within the list, by index: from lo up to hi
    int32_t per_task;   // Blocks in a task; the last has what's left
    uint32_t tasks;
    uint8_t **copies;   // Each task's copy of its blocks' elements, once it's run
    uint64_t steps;     // Blocks in all: how much work it is
    bool apart;         // The steps may change the list by another of its names (purr_par_list_next)
} purr_par_list;

// Sets `l` up to go over a world's list `list` of elements of `size` bytes, in
// blocks of `block` elements starting at `offset`. `cost` is what purrc
// reckons a step costs: steps that cost much go fewer to a task, so a short
// list of them still shares out over every thread. Only how the steps are
// shared out depends on it, never what they make.
void purr_par_list_begin(purr_par_list *l, purr_list *list, uint32_t size, int32_t block, int32_t offset, uint64_t cost);

// Task `task`'s blocks, by index: from *from up to *to. Its copy of their
// elements, as the loop found them, which its steps write: the first is the
// element `offset + *from * block`.
void *purr_par_list_task(purr_par_list *l, uint32_t task, int32_t *from, int32_t *to);

// Puts what the steps changed into the list and lets the copies go.
void purr_par_list_end(purr_par_list *l);

// For a loop whose steps run one after another, as they change objects several places have (`l->apart`), its list maybe
// among them: the first element past `at` (-1: of all) that a step wrote and the list still has, or -1, and what it wrote.
// The code puts each in the list as any element, before the loop's end, which then puts none.
int32_t purr_par_list_next(const purr_par_list *l, int32_t at);
const void *purr_par_list_made(const purr_par_list *l, int32_t at);
