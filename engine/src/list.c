#include "purr/list.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "purr/text.h"
#include "asset_store.h"

#define OFFSET(at) purr_handle_offset(at)

static void *items(purr_block *b)
{
    return b + 1;
}

static bool in_world(const uint32_t where)
{
    return purr_heap_of(where) != NULL;
}

// Whether a list at `where` has a block of its own to change: in its world's
// heap, or in the scratch area for a list that's no world's. One that doesn't
// borrows another's, which stays as it is. A world's own block may be in the
// heap of another run than `where` says (purr/heap.h, A heap in runs): it is
// changed where it is, through its own heap, and what's made for it goes in
// `where`'s.
static bool own_block(const purr_list l, const uint32_t where)
{
    if (purr_pack_holds(l.at)) return false;
    const purr_block *b = purr_block_at(l.at);
    if (b && b->b == PURR_LIST_ASSET) return false;
    return in_world(where) ? purr_handle_in(l.at, where) : purr_handle_where(l.at) == PURR_IN_SCRATCH;
}

// A list in chunks: its block lists each chunk's heap offset.
static uint64_t *directory(purr_block *b)
{
    return (uint64_t *)(void *)(b + 1);
}

static uint32_t directory_room(const purr_block *b)
{
    return (uint32_t)((((uint64_t)16u << purr_block_class(b)) - sizeof(purr_block)) / sizeof(uint64_t));
}

uint8_t *purr_list_loop_chunk(purr_list_loop *v, const uint32_t n, const uint32_t way, const bool write)
{
    const uint64_t chunk = v->directory[n];
    if (write) {
        purr_heap *heap = purr_heap_of(v->where);
        if (!heap) return NULL; // The confirmed world's, which nothing changes
        v->chunk[way] = (uint8_t *)(purr_heap_write(heap, chunk) + 1);
        v->own[way] = true;
    } else {
        const purr_heap *heap = purr_heap_read(v->where);
        purr_page *const *pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
        const purr_page *c = __atomic_load_n(&pages[chunk >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
        v->chunk[way] = (uint8_t *)(uintptr_t)purr_page_data(c) + sizeof(purr_block);
        v->own[way] = false;
    }
    v->tag[way] = n + 1u;
    return v->chunk[way];
}

uint8_t *purr_list_loop_own(purr_list_loop *v)
{
    if (!v->block) return NULL; // An asset's, or the pack's: prepared before a loop that writes it
    purr_heap *heap = purr_heap_of(v->where);
    if (!heap) return NULL;
    v->flat = (uint8_t *)(purr_heap_write(heap, v->block) + 1);
    v->flat_own = true;
    return v->flat;
}

const void *purr_list_cache_fill(purr_list_cache *c, const purr_list l, const int32_t i, const uint32_t size)
{
    // Another chunk of the list the cache holds, nothing moved since: its header and heap are the ones found, so
    // the chunk is the directory's and the page table's, and nothing else is looked up again
    if (c->at && c->at == l.at && c->heap && __atomic_load_n(c->moved, __ATOMIC_RELAXED) == c->moves && (c->header->b & PURR_LIST_CHUNKED)
        && (uint32_t)i < c->header->a) {
        const uint32_t n = (uint32_t)i / c->count;
        const uint64_t chunk = ((const uint64_t *)(const void *)(c->header + 1))[n];
        purr_page *const *pages = __atomic_load_n(&c->heap->page, __ATOMIC_ACQUIRE);
        const purr_page *p = __atomic_load_n(&pages[chunk >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
        c->first = n * c->count;
        c->elements = (const uint8_t *)purr_page_data(p) + sizeof(purr_block);
        c->writable = c->adds = false;
        return c->elements + (size_t)((uint32_t)i - c->first) * size;
    }
    *c = (purr_list_cache){0};
    if (purr_list_in_scratch_own(l.at)) return purr_list_scratch_fill(c, l, i, size);
    // A pack's asset isn't cached: it isn't written in place
    const purr_heap *heap = l.at ? purr_heap_read(purr_handle_where(l.at)) : NULL;
    if (!heap) return purr_list_at(l, i, size);
    const uint32_t moves = __atomic_load_n(&heap->moves, __ATOMIC_RELAXED); // Before finding anything
    const void *found = purr_list_at(l, i, size);
    if (!found) return NULL;
    purr_page *const *pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
    const purr_page *p = __atomic_load_n(&pages[OFFSET(l.at) >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    const purr_block *b =
        (const purr_block *)(const void *)((const uint8_t *)purr_page_data(p) + (size_t)(OFFSET(l.at) - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)));
    *c = (purr_list_cache){l.at, moves, &heap->moves, heap, b, 0, b->a, (const uint8_t *)(b + 1), false, false};
    if (b->b == PURR_LIST_ASSET) c->elements = (const uint8_t *)found - (size_t)(uint32_t)i * size;
    if (b->b & PURR_LIST_CHUNKED) {
        const uint32_t per = PURR_LIST_CHUNK / size;
        c->first = (uint32_t)i / per * per;
        c->count = per;
        c->elements = (const uint8_t *)found - (size_t)((uint32_t)i - c->first) * size;
    }
    return found;
}

void *purr_list_cache_fill_mut(purr_list_cache *c, const purr_list l, const int32_t i, const uint32_t size)
{
    *c = (purr_list_cache){0};
    if (purr_list_in_scratch_own(l.at)) return purr_list_scratch_fill(c, l, i, size);
    // A pack's asset isn't cached: it isn't written in place
    purr_heap *heap = l.at ? purr_heap_of(purr_handle_where(l.at)) : NULL;
    if (!heap) return purr_list_at_mut(l, i, size);
    // Its header's page read as purr_heap_block reads it, as another run's thread may be putting a copy of it in
    // the table (purr_list_at_mut)
    purr_page *const *pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
    purr_page *p = __atomic_load_n(&pages[OFFSET(l.at) >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    const purr_block *b =
        (const purr_block *)(const void *)((const uint8_t *)purr_page_data(p) + (size_t)(OFFSET(l.at) - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)));
    if (!(b->b & PURR_LIST_CHUNKED)) { // Side by side, as purr_list_at_mut has them, its block found the once
        if (i < 0 || (uint32_t)i >= b->a || b->b == PURR_LIST_ASSET) return NULL;
        const purr_block *own = purr_heap_write_in(heap, p, OFFSET(l.at)); // Its page the heap's own from here on
        const uint32_t moves = __atomic_load_n(&heap->moves, __ATOMIC_RELAXED); // After: a page just copied counts
        *c = (purr_list_cache){l.at, moves, &heap->moves, heap, own, 0, own->a, (const uint8_t *)(own + 1), true, false};
        return (uint8_t *)(uintptr_t)(own + 1) + (size_t)(uint32_t)i * size;
    }
    void *found = purr_list_page_at_mut(heap, p, OFFSET(l.at), i, size); // The chunk's page the heap's own from here on
    if (!found) return NULL;
    const uint32_t moves = __atomic_load_n(&heap->moves, __ATOMIC_RELAXED); // After: a page just copied counts
    // The header's page again, after `moves`: another thread may have put a copy of it in the table since
    pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
    p = __atomic_load_n(&pages[OFFSET(l.at) >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    b = (const purr_block *)(const void *)((const uint8_t *)purr_page_data(p) + (size_t)(OFFSET(l.at) - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)));
    *c = (purr_list_cache){l.at, moves, &heap->moves, heap, b, 0, b->a, (const uint8_t *)(b + 1), true, false};
    if (b->b & PURR_LIST_CHUNKED) {
        const uint32_t per = PURR_LIST_CHUNK / size;
        c->first = (uint32_t)i / per * per;
        c->count = per;
        c->elements = (const uint8_t *)found - (size_t)((uint32_t)i - c->first) * size;
    }
    return found;
}

int32_t purr_list_cache_count_fill(purr_list_cache *c, const purr_list l, const uint32_t size)
{
    const int32_t count = purr_list_count(l);
    // An empty list has no run to hold; a pack's asset isn't cached (purr_list_cache_fill leaves the cache empty)
    if (count > 0) (void)purr_list_cache_fill(c, l, 0, size);
    return count;
}

int32_t purr_list_read_count(const purr_heaps *heaps, const purr_list l)
{
    if (purr_pack_holds(l.at)) return purr_list_count(l);
    return l.at ? (int32_t)purr_heap_block(purr_heaps_read(heaps, l.at), OFFSET(l.at))->a : 0;
}

const void *purr_list_read(const purr_heaps *heaps, const purr_list l, const int32_t i, const uint32_t size)
{
    if (purr_pack_holds(l.at)) return purr_list_at(l, i, size);
    if (i < 0 || i >= purr_list_read_count(heaps, l)) return NULL;
    const purr_heap *heap = purr_heaps_read(heaps, l.at);
    const purr_block *b = purr_heap_block(heap, OFFSET(l.at));
    if (b->b == PURR_LIST_ASSET) {
        const purr_asset_data *data = purr_asset_find(heap, (const uint8_t *)(b + 1));
        return data && data->element == size && data->count == b->a ? data->bytes + (size_t)(uint32_t)i * size : NULL;
    }
    if (!(b->b & PURR_LIST_CHUNKED)) return (const char *)(b + 1) + (size_t)i * size;
    uint32_t place;
    const uint64_t chunk = purr_list_chunk(b, (uint32_t)i, size, &place);
    return (const char *)(purr_heap_block(heap, chunk) + 1) + place;
}

void *purr_list_at_in(purr_heaps *heaps, const purr_list l, const int32_t i, const uint32_t size)
{
    if (!heaps || !l.at || i < 0) return NULL;
    purr_heap *heap = purr_heaps_of(heaps, purr_handle_where(l.at) >> PURR_WHERE_HEAP_SHIFT);
    purr_block *b = purr_heap_write(heap, OFFSET(l.at));
    if ((uint32_t)i >= b->a) return NULL;
    if (!(b->b & PURR_LIST_CHUNKED)) return (char *)(b + 1) + (size_t)(uint32_t)i * size;
    uint32_t place;
    const uint64_t chunk = purr_list_chunk(b, (uint32_t)i, size, &place);
    return (char *)(purr_heap_write(heap, chunk) + 1) + place;
}

void purr_list_copy_to(const purr_list l, void *dst, const uint32_t count, const uint32_t size)
{
    if (!count || !size) return;
    uint8_t *out = dst;
    const purr_block *b = l.at ? purr_block_at(l.at) : NULL;
    if (!b) {
        memset(out, 0, (size_t)count * size);
        return;
    }
    const uint32_t have = b->a < count ? b->a : count;
    const uint32_t per = (b->b & PURR_LIST_CHUNKED) && b->b != PURR_LIST_ASSET ? PURR_LIST_CHUNK / size : have;
    for (uint32_t i = 0; i < have;) {
        const uint32_t n = have - i < per ? have - i : per;
        const void *src = purr_list_at(l, (int32_t)i, size);
        if (src) memcpy(out + (size_t)i * size, src, (size_t)n * size);
        else memset(out + (size_t)i * size, 0, (size_t)n * size);
        i += n;
    }
    if (have < count) memset(out + (size_t)have * size, 0, (size_t)(count - have) * size);
}

// The elements from `i` on that are side by side with it, as far as the end
// of the list or of i's chunk: where they start, and how many there are.
static char *run(const purr_list l, const uint32_t i, const uint32_t size, const bool write, uint32_t *n)
{
    const purr_block *b = purr_block_at(l.at);
    const uint32_t count = b->a;
    if (b->b & PURR_LIST_CHUNKED) {
        const uint32_t per = PURR_LIST_CHUNK / size;
        const uint32_t left = per - i % per;
        *n = left < count - i ? left : count - i;
    } else {
        *n = count - i;
    }
    return write ? purr_list_at_mut(l, (int32_t)i, size) : purr_list_at(l, (int32_t)i, size);
}

// Copies the first `count` elements of `from` over those of `to`, which has
// that many already.
static void copy_elements(const purr_list to, const purr_list from, const uint32_t count, const uint32_t size)
{
    uint32_t i = 0;
    while (i < count) {
        uint32_t room, have;
        char *dst = run(to, i, size, true, &room); // First: it can give a page a copy of its own
        const char *src = run(from, i, size, false, &have);
        uint32_t n = room < have ? room : have;
        if (n > count - i) n = count - i;
        memmove(dst, src, (size_t)n * size);
        i += n;
    }
}

// A new block for `capacity` elements side by side, where a list at `where`
// keeps them: its world's heap, or the scratch area. Returns its tagged
// offset, or 0 when they'd take more than a block holds.
static purr_handle new_block(const uint32_t where, const uint32_t capacity, const uint32_t size)
{
    const uint64_t bytes = (uint64_t)capacity * size;
    purr_heap *heap = purr_heap_of(where);
    if (heap && bytes > UINT32_MAX - sizeof(purr_block)) return 0;
    purr_handle at = 0;
    purr_block *b;
    if (heap) {
        const uint64_t block = purr_heap_alloc(heap, (uint32_t)bytes);
        b = purr_heap_write(heap, block);
        at = purr_handle_of(where, block);
    } else {
        b = purr_scratch_block(bytes, "a list", &at);
    }
    b->a = 0;
    b->b = capacity;
    return at;
}

// Gives back a block that was a list's own, with its chunks: freed with the
// world's others, or left in the scratch area, which goes back in one piece.
static void drop_block(const uint32_t where, const purr_handle at)
{
    if (!purr_heap_of(where) || !at || !purr_handle_in(at, where)) return;
    purr_heap *heap = purr_heap_of(purr_handle_where(at)); // Its own: the heap of the run it was made in
    const purr_block *b = purr_heap_block(heap, OFFSET(at));
    if (b->b == PURR_LIST_ASSET) {
        // Another run's heap's leases are that run's thread's meanwhile
        if (purr_heap_away(heap)) purr_heap_drop_later(heap, (const uint8_t *)(b + 1), OFFSET(at));
        else purr_asset_drop(heap, (const uint8_t *)(b + 1), OFFSET(at));
    }
    if (b->b & PURR_LIST_CHUNKED) {
        const uint32_t chunks = b->b & ~PURR_LIST_CHUNKED;
        for (uint32_t k = 0; k < chunks; k++) purr_heap_release(heap, directory((purr_block *)(uintptr_t)b)[k]);
    }
    purr_heap_release(heap, OFFSET(at));
}

// Room for `need` elements in chunks, for a world's list: more chunks, listed
// in the list's block while it has room, or else in a new block that takes
// its place. A list that wasn't in chunks of its own has its elements copied
// into them.
static void grow_chunks(purr_list *l, const uint32_t need, const uint32_t size, const uint32_t where, const bool own)
{
    purr_heap *heap = purr_heap_of(where);
    const purr_block *b = purr_block_at(l->at);
    const uint32_t count = b ? b->a : 0;
    const uint32_t per = PURR_LIST_CHUNK / size;
    const uint32_t chunks = (need + per - 1u) / per;
    // Its chunks stay only in the heap that gives it more: a block lists its chunks by their offsets there. A
    // list made in another run's heap moves here whole, as one that wasn't in chunks does
    const uint32_t kept = b && own && (b->b & PURR_LIST_CHUNKED) && purr_handle_where(l->at) == where ? b->b & ~PURR_LIST_CHUNKED : 0u;

    uint64_t block = OFFSET(l->at);
    if (!kept || directory_room(b) < chunks) {
        uint32_t room = 4u;
        while (room < chunks) room *= 2u;
        block = purr_heap_alloc(heap, room * (uint32_t)sizeof(uint64_t));
        purr_block *h = purr_heap_write(heap, block);
        h->a = count;
        h->b = PURR_LIST_CHUNKED | kept;
        // The old block's list of chunks, read after the new one is made: it
        // can give the heap another page
        if (kept) memcpy(directory(h), directory(purr_heap_block(heap, OFFSET(l->at))), kept * sizeof(uint64_t));
    }
    for (uint32_t k = kept; k < chunks; k++) {
        const uint64_t chunk = purr_heap_alloc(heap, PURR_LIST_CHUNK);
        purr_block *h = purr_heap_write(heap, block);
        directory(h)[k] = chunk;
        h->b = PURR_LIST_CHUNKED | (k + 1u);
    }

    const purr_list grown = {purr_handle_of(where, block)};
    if (grown.at != l->at) {
        if (!kept && count) copy_elements(grown, *l, count, size);
        if (kept) purr_heap_release(heap, OFFSET(l->at)); // Its chunks are the new block's
        else if (own) drop_block(where, l->at);
        *l = grown;
    }
}

// Room for `more` elements: in the list's own block, grown if it's full, and
// moved into a block of its own if it borrowed one. A world's list keeps its
// elements in chunks once they take more than a page. False when the list is
// as big as one gets.
static bool reserve(purr_list *l, const uint32_t more, const uint32_t size, const uint32_t where)
{
    const purr_block *asset = purr_block_at(l->at);
    if (asset && asset->b == PURR_LIST_ASSET) purr_list_prepare(l, size, where);
    const purr_block *b = purr_block_at(l->at);
    const uint32_t count = b ? b->a : 0;
    const bool own = !b || own_block(*l, where);
    const uint32_t per = size <= PURR_LIST_CHUNK ? PURR_LIST_CHUNK / size : 0u;
    const uint64_t capacity = !b                            ? 0u
                              : b->b & PURR_LIST_CHUNKED ? (uint64_t)(b->b & ~PURR_LIST_CHUNKED) * per
                                                          : b->b;
    const uint64_t need = (uint64_t)count + more;
    if (b && own && need <= capacity) return true;
    if (need > INT32_MAX) return false; // Its count is an int
    if (in_world(where) && per && need > per) {
        grow_chunks(l, (uint32_t)need, size, where, own);
        return true;
    }
    uint32_t room = b && !(b->b & PURR_LIST_CHUNKED) && b->b ? b->b : 4u;
    while (room < need) room *= 2u;
    if (in_world(where) && per && room > per) room = per; // As many as fit in a page, before it's in chunks
    const purr_handle at = new_block(in_world(where) ? where : PURR_IN_SCRATCH, room, size);
    if (!at) return false;
    purr_block_write(at)->a = count;
    if (count) copy_elements((purr_list){at}, *l, count, size);
    if (own) drop_block(where, l->at);
    l->at = at;
    return true;
}

// purr_list_add to a world's list that has room for one more in a block of its own, as nearly every one has: what
// purr_list_insert does there, its heap, its block and its chunk each found once. NULL for any other, left as it is.
// (It's zeros already: what's past a world's list's count is, purr_list_resize)
static void *add_in_place(const purr_list l, const uint32_t size, const uint32_t where)
{
    if (!l.at || purr_handle_where(l.at) == PURR_IN_SCRATCH || !purr_handle_in(l.at, where)) return NULL;
    purr_heap *heap = purr_heap_of(purr_handle_where(l.at));
    if (!heap) return NULL;
    const purr_block *b = purr_heap_block(heap, OFFSET(l.at));
    if (b->b == PURR_LIST_ASSET) return NULL;
    const uint32_t count = b->a, per = b->b & PURR_LIST_CHUNKED ? PURR_LIST_CHUNK / size : 0u;
    if (count >= (per ? (uint64_t)(b->b & ~PURR_LIST_CHUNKED) * per : b->b)) return NULL;
    purr_block *own = purr_heap_write(heap, OFFSET(l.at));
    own->a = count + 1u;
    char *at = per ? (char *)(purr_heap_write(heap, directory(own)[count / per]) + 1) + (size_t)(count % per) * size
                   : (char *)items(own) + (size_t)count * size;
    return at;
}

void *purr_list_add(purr_list *l, const uint32_t size, const uint32_t where)
{
    if (where != PURR_IN_SCRATCH) { // (Those come here to grow)
        void *at = add_in_place(*l, size, where);
        if (at) return at;
    }
    return purr_list_insert(l, purr_list_count(*l), size, where);
}

void *purr_list_cache_add(purr_list_cache *c, purr_list *l, const uint32_t size, const uint32_t where)
{
    void *at = purr_list_add(l, size, where); // Its block's page and its chunk's are the heap's own from here on
    *c = (purr_list_cache){0};
    if (!at) return NULL;
    if (purr_handle_where(l->at) == PURR_IN_SCRATCH) { // (What's past its count isn't zero there: purr_list_cached_add)
        const purr_block *b = purr_block_at(l->at);
        *c = (purr_list_cache){l->at, purr_scratch_moves, &purr_scratch_moves, NULL, b, 0, b->b, (const uint8_t *)(b + 1), true, true};
        return at;
    }
    purr_heap *heap = purr_heap_of(purr_handle_where(l->at));
    if (!heap) return at;
    const uint32_t moves = __atomic_load_n(&heap->moves, __ATOMIC_RELAXED); // After: a page just copied counts
    const purr_block *b = purr_heap_block(heap, OFFSET(l->at));
    *c = (purr_list_cache){l->at, moves, &heap->moves, heap, b, 0, b->b, (const uint8_t *)(b + 1), true, true};
    if (b->b & PURR_LIST_CHUNKED) {
        const uint32_t per = PURR_LIST_CHUNK / size, i = b->a - 1u;
        c->first = i / per * per;
        c->count = per;
        c->elements = (const uint8_t *)at - (size_t)(i - c->first) * size;
    }
    return at;
}

void purr_list_add_zeros(purr_list *l, uint32_t more, const uint32_t size, const uint32_t where)
{
    while (more && size) {
        // Grown as one more element grows it, so its blocks and chunks are made in the order purr_list_add
        // makes them; then as many as the room it has now takes
        if (!reserve(l, 1, size, where)) return;
        purr_block *b = purr_block_write(l->at);
        const bool chunked = (b->b & PURR_LIST_CHUNKED) != 0;
        const uint64_t capacity = chunked ? (uint64_t)(b->b & ~PURR_LIST_CHUNKED) * (PURR_LIST_CHUNK / size) : b->b;
        const uint32_t take = capacity - b->a < more ? (uint32_t)(capacity - b->a) : more;
        // (A world's list has zeros past its count, as purr_list_resize says; one in chunks is a world's)
        if (!chunked && !in_world(where)) memset((char *)items(b) + (size_t)b->a * size, 0, (size_t)take * size);
        b->a += take;
        more -= take;
    }
}

void *purr_list_insert(purr_list *l, int32_t i, const uint32_t size, const uint32_t where)
{
    if (!reserve(l, 1, size, where)) return NULL;
    purr_block *b = purr_block_write(l->at);
    const int32_t count = (int32_t)b->a;
    if (i < 0) i = 0;
    if (i > count) i = count;
    b->a++;
    if (b->b & PURR_LIST_CHUNKED) {
        // The ones after it move along one by one, from the last, across chunks
        for (int32_t k = count; k > i; k--) {
            char *dst = purr_list_at_mut(*l, k, size);
            memcpy(dst, purr_list_at(*l, k - 1, size), size);
        }
        char *at = purr_list_at_mut(*l, i, size);
        memset(at, 0, size);
        return at;
    }
    char *at = (char *)items(b) + (size_t)i * size;
    memmove(at + size, at, (size_t)(count - i) * size);
    memset(at, 0, size);
    return at;
}

void purr_list_remove_at(purr_list *l, const int32_t i, const uint32_t size)
{
    const int32_t count = purr_list_count(*l);
    if (i < 0 || i >= count) return;
    purr_list_prepare(l, size, purr_handle_world(l->at) == PURR_IN_VERIFIED ? PURR_IN_SCRATCH : purr_handle_where(l->at));
    purr_block *b = purr_block_write(l->at);
    if (b->b & PURR_LIST_CHUNKED) {
        for (int32_t k = i; k + 1 < count; k++) {
            char *dst = purr_list_at_mut(*l, k, size);
            memcpy(dst, purr_list_at(*l, k + 1, size), size);
        }
        memset(purr_list_at_mut(*l, count - 1, size), 0, size); // Freed space is zero, as in the heap
        b->a--;
        return;
    }
    char *at = (char *)items(b) + (size_t)i * size;
    memmove(at, at + size, (size_t)(count - i - 1) * size);
    b->a--;
    memset((char *)items(b) + (size_t)b->a * size, 0, size);
}

void purr_list_clear(purr_list *l, const uint32_t size)
{
    const uint32_t count = (uint32_t)purr_list_count(*l);
    if (count == 0) return;
    const purr_block *b = purr_block_at(l->at);
    if (purr_pack_holds(l->at) || b->b == PURR_LIST_ASSET) {
        purr_list_release(l, purr_handle_where(l->at));
        return;
    }
    // It keeps its block, and its chunks, zeroed, for what's added next.
    for (uint32_t i = 0; i < count;) {
        uint32_t n;
        char *at = run(*l, i, size, true, &n);
        memset(at, 0, (size_t)n * size);
        i += n;
    }
    purr_block_write(l->at)->a = 0;
}

// Leaves a list its first `count` elements, of the more it has. In a world,
// what the rest took is zero afterwards, as freed space is in the heap, whose
// pages' hashes cover it: the end of the last chunk it keeps is zeroed, the
// chunks past it go back to the heap, and the list's block goes with them
// when it keeps none.
static void cut(purr_list *l, const uint32_t count, const uint32_t size, const uint32_t where)
{
    if (!own_block(*l, where)) { // Another's block: a block of its own, with what it keeps
        const purr_list borrowed = *l;
        l->at = 0;
        if (count && reserve(l, count, size, where)) {
            purr_block_write(l->at)->a = count;
            copy_elements(*l, borrowed, count, size);
        }
        if (!purr_pack_holds(borrowed.at)) drop_block(where, borrowed.at);
        return;
    }
    purr_heap *heap = purr_heap_of(where);
    if (!heap) { // The scratch area's memory is whatever was there, and nothing reads past the count
        purr_block_write(l->at)->a = count;
        return;
    }
    heap = purr_heap_of(purr_handle_where(l->at)); // Its own: the heap of the run it was made in
    purr_block *b = purr_heap_write(heap, OFFSET(l->at));
    const uint32_t had = b->a;
    if (!(b->b & PURR_LIST_CHUNKED)) {
        memset((char *)items(b) + (size_t)count * size, 0, (size_t)(had - count) * size);
        b->a = count;
        return;
    }
    if (!count) {
        purr_list_release(l, where);
        return;
    }
    const uint32_t per = PURR_LIST_CHUNK / size;
    const uint32_t chunks = b->b & ~PURR_LIST_CHUNKED;
    const uint32_t keep = (count + per - 1u) / per;
    const uint32_t end = had < keep * per ? had : keep * per; // As far as its elements went in the chunks it keeps
    if (end > count) memset(purr_list_at_mut(*l, (int32_t)count, size), 0, (size_t)(end - count) * size);
    for (uint32_t k = keep; k < chunks; k++) {
        purr_heap_release(heap, directory(b)[k]);
        directory(b)[k] = 0;
    }
    b->b = PURR_LIST_CHUNKED | keep;
    b->a = count;
}

void purr_list_resize(purr_list *l, const int32_t count, const uint32_t size, const uint32_t where)
{
    const uint32_t want = count > 0 ? (uint32_t)count : 0u;
    const uint32_t had = (uint32_t)purr_list_count(*l);
    if (want < had) {
        cut(l, want, size, where);
        return;
    }
    if (want == had || !reserve(l, want - had, size, where)) return;
    purr_block *b = purr_block_write(l->at);
    // A world's list has zeros past its count: its heap's blocks start zeroed,
    // and whatever takes elements out zeroes where they were. The scratch
    // area's memory is whatever was there.
    if (!in_world(where)) memset((char *)items(b) + (size_t)had * size, 0, (size_t)(want - had) * size);
    b->a = want;
}

purr_list purr_list_copy(const purr_list l, const uint32_t size)
{
    if (purr_asset_list(l) || purr_asset_pack(l, size)) return l;
    purr_list out = {0};
    const int32_t count = purr_list_count(l);
    if (count <= 0) return out;
    purr_handle at;
    purr_block *b = purr_scratch_block((uint64_t)count * size, "a list", &at);
    b->a = (uint32_t)count;
    b->b = (uint32_t)count;
    out.at = at;
    purr_list_copy_to(l, items(b), (uint32_t)count, size);
    return out;
}

static purr_list list_from_heap(purr_heap *heap, const uint32_t where, const void *elements, const purr_list from,
                                const uint32_t count, const uint32_t size)
{
    if (!count || !size) return (purr_list){0};
    const uint32_t per = size <= PURR_LIST_CHUNK ? PURR_LIST_CHUNK / size : 0u;
    if (per && count > per) {
        const uint32_t chunks = (count + per - 1u) / per;
        uint32_t room = 4u;
        while (room < chunks) room *= 2u;
        purr_heap_reserve_pages(heap, chunks + 1u);
        const uint64_t block = purr_heap_alloc(heap, room * (uint32_t)sizeof(uint64_t));
        purr_block *h = purr_heap_write(heap, block);
        h->a = count;
        h->b = PURR_LIST_CHUNKED;
        for (uint32_t k = 0; k < chunks; k++) {
            const uint32_t first = k * per;
            const uint32_t n = count - first < per ? count - first : per;
            const uint32_t chunk_bytes = n * size;
            const uint64_t chunk = purr_heap_alloc_unzeroed(heap, PURR_LIST_CHUNK, chunk_bytes);
            const void *src = from.at ? purr_list_at(from, (int32_t)first, size)
                                      : elements ? (const uint8_t *)elements + (size_t)first * size : NULL;
            if (src) memcpy(purr_heap_write(heap, chunk) + 1, src, chunk_bytes);
            else memset(purr_heap_write(heap, chunk) + 1, 0, chunk_bytes);
            purr_block *dir = purr_heap_write(heap, block);
            directory(dir)[k] = chunk;
            dir->b = PURR_LIST_CHUNKED | (k + 1u);
        }
        return (purr_list){purr_handle_of(where, block)};
    }
    uint32_t room = 4u;
    while (room < count) room *= 2u;
    if (per && room > per) room = per;
    const uint64_t bytes = (uint64_t)room * size;
    if (bytes > UINT32_MAX - sizeof(purr_block)) return (purr_list){0};
    const uint32_t filled = count * size;
    const uint64_t block = purr_heap_alloc_unzeroed(heap, (uint32_t)bytes, filled);
    purr_block *b = purr_heap_write(heap, block);
    b->a = count;
    b->b = room;
    if (from.at) purr_list_copy_to(from, items(b), count, size);
    else if (elements) memcpy(items(b), elements, filled);
    else memset(items(b), 0, filled);
    return (purr_list){purr_handle_of(where, block)};
}

purr_list purr_list_from(const void *elements, const int32_t count, const uint32_t size)
{
    purr_list out = {0};
    if (count <= 0) return out;
    purr_handle at;
    purr_block *b = purr_scratch_block((uint64_t)count * size, "a list", &at);
    memcpy(items(b), elements, (size_t)count * size);
    b->a = (uint32_t)count;
    b->b = (uint32_t)count;
    out.at = at;
    return out;
}

purr_list purr_list_from_in(const void *elements, const int32_t count, const uint32_t size, const uint32_t where)
{
    if (count <= 0 || !size) return (purr_list){0};
    purr_heap *heap = purr_heap_of(where);
    if (!heap) return purr_list_from(elements, count, size);
    return list_from_heap(heap, where, elements, (purr_list){0}, (uint32_t)count, size);
}

void purr_list_set(purr_list *to, const purr_list value, const uint32_t size, const uint32_t where)
{
    if (!in_world(where)) {
        *to = value;
        return;
    }
    const int32_t count = purr_list_count(value);
    purr_asset_data *data = purr_asset_list(value);
    if (!data) data = purr_asset_pack(value, size);
    const purr_asset_data *kept = to->at && purr_handle_in(to->at, where) ? purr_asset_list(*to) : NULL;
    if (data && kept && memcmp(data->id, kept->id, 32) == 0) return;
    if (data && (!to->at || !own_block(*to, where))) {
        purr_heap *heap = purr_heap_of(where);
        purr_list_release(to, where);
        const uint64_t block = purr_heap_alloc(heap, 32u);
        purr_asset_use(heap, data, block);
        purr_block *header = purr_heap_write(heap, block);
        header->a = data->count;
        header->b = PURR_LIST_ASSET;
        memcpy(header + 1, data->id, 32);
        to->at = purr_handle_of(where, block);
        return;
    }
    purr_list_clear(to, size);
    if (count == 0 || !reserve(to, (uint32_t)count, size, where)) return;
    purr_block_write(to->at)->a = (uint32_t)count;
    copy_elements(*to, value, (uint32_t)count, size);
    // Where its elements came from, a hint for packing it: left out for a block kept in another run's heap,
    // whose hints are that run's thread's meanwhile
    purr_heap *home = purr_heap_of(purr_handle_where(to->at));
    if (data && !purr_heap_away(home)) purr_asset_origin_list(home, *to, data);
}

void purr_list_prepare_borrowed(purr_list *l, const uint32_t size, const uint32_t where)
{
    if (!l || !l->at) return;
    purr_asset_data *data = purr_asset_list(*l);
    if (!data && !purr_pack_holds(l->at)) return;
    const purr_list from = *l;
    const int32_t count = purr_list_count(from);
    l->at = 0;
    if (count > 0 && reserve(l, (uint32_t)count, size, where)) {
        purr_block_write(l->at)->a = (uint32_t)count;
        copy_elements(*l, from, (uint32_t)count, size);
    }
    if (data && in_world(where)) purr_asset_origin_list(purr_heap_of(where), *l, data);
    drop_block(where, from.at);
}

void purr_list_own(purr_list *l, const uint32_t size, const uint32_t where)
{
    if (!in_world(where) || !l->at) return;
    const purr_list borrowed = *l;
    l->at = 0;
    purr_list_set(l, borrowed, size, where);
}

void purr_list_capture(purr_list *l, const uint32_t size, purr_heaps *dst, const uint32_t where)
{
    if (!dst || !l || !l->at || !size) return;
    purr_heap *target = purr_heaps_of(dst, 0u);
    if (!purr_pack_holds(l->at) && purr_handle_where(l->at) != PURR_IN_SCRATCH) {
        const purr_block *b = purr_block_at(l->at);
        if (b && b->b != PURR_LIST_ASSET && purr_heap_of(purr_handle_where(l->at)) == target) return;
    }
    *l = list_from_heap(target, where, NULL, *l, (uint32_t)purr_list_count(*l), size);
}

void purr_list_release(purr_list *l, const uint32_t where)
{
    drop_block(where, l->at);
    l->at = 0;
}

// Bottom-up merges of runs twice as long each pass, between the elements and as much room again (`temp`); a tie takes
// the left run's element, so equal ones keep their order. The elements end up where they were.
static void merge_sort(char *flat, char *temp, const uint32_t n, const uint32_t size,
                       bool (*before)(const void *ctx, const void *a, const void *b), const void *ctx)
{
    char *src = flat;
    char *dst = temp;
    for (uint32_t width = 1; width < n; width *= 2) {
        for (uint32_t lo = 0; lo < n; lo += 2 * width) {
            const uint32_t mid = lo + width < n ? lo + width : n;
            const uint32_t hi = lo + 2 * width < n ? lo + 2 * width : n;
            uint32_t i = lo, j = mid, k = lo;
            while (i < mid && j < hi) {
                const bool right_first = before(ctx, src + (size_t)j * size, src + (size_t)i * size);
                memcpy(dst + (size_t)k++ * size, src + (size_t)(right_first ? j++ : i++) * size, size);
            }
            if (i < mid) memcpy(dst + (size_t)k * size, src + (size_t)i * size, (size_t)(mid - i) * size);
            if (j < hi) memcpy(dst + (size_t)(k + (mid - i)) * size, src + (size_t)j * size, (size_t)(hi - j) * size);
        }
        char *swap = src;
        src = dst;
        dst = swap;
    }
    if (src != flat) memcpy(flat, src, (size_t)n * size);
}

// A list's elements side by side, for a sort to move
static char *sort_begin(purr_list *l, const uint32_t size, bool *copied)
{
    purr_list_prepare(l, size, purr_handle_world(l->at) == PURR_IN_VERIFIED ? PURR_IN_SCRATCH : purr_handle_where(l->at));
    return purr_list_flatten(*l, size, true, copied);
}

void purr_list_sort(purr_list *l, const uint32_t size, bool (*before)(const void *ctx, const void *a, const void *b),
                    const void *ctx)
{
    const uint32_t n = (uint32_t)purr_list_count(*l);
    if (n < 2) return;
    bool copied;
    char *flat = sort_begin(l, size, &copied);
    const uint64_t mark = purr_scratch_mark();
    char *temp = purr_scratch_memory((size_t)n * size);
    const uint64_t called = purr_scratch_mark();
    merge_sort(flat, temp, n, size, before, ctx);
    purr_scratch_reset_called(mark, called);
    purr_list_unflatten(*l, flat, size, true, copied);
}

// An element's key, and where it was
typedef struct sort_key {
    uint64_t key;
    uint32_t from;
} sort_key;

enum { SORT_FEW = 32 }; // So many keys are put in order one by one, more by their bytes

// Keys in order, equal ones as they came, in `keys` or in `room` (as many again): which is returned
static sort_key *sort_keys(sort_key *keys, sort_key *room, const uint32_t n)
{
    if (n <= SORT_FEW) {
        for (uint32_t i = 1; i < n; i++) {
            const sort_key k = keys[i];
            uint32_t at = i;
            for (; at > 0 && k.key < keys[at - 1].key; at--) keys[at] = keys[at - 1];
            keys[at] = k;
        }
        return keys;
    }
    // From the lowest byte up, each pass keeping the last one's order; a byte that is the same in every key needs none
    uint64_t differ = 0;
    for (uint32_t i = 1; i < n; i++) differ |= keys[i].key ^ keys[0].key;
    for (uint32_t shift = 0; shift < 64; shift += 8) {
        if (!(differ >> shift & 0xFFu)) continue;
        uint32_t at[256] = {0};
        for (uint32_t i = 0; i < n; i++) at[keys[i].key >> shift & 0xFFu]++;
        uint32_t sum = 0;
        for (int b = 0; b < 256; b++) {
            const uint32_t count = at[b];
            at[b] = sum;
            sum += count;
        }
        for (uint32_t i = 0; i < n; i++) room[at[keys[i].key >> shift & 0xFFu]++] = keys[i];
        sort_key *swap = keys;
        keys = room;
        room = swap;
    }
    return keys;
}

void purr_list_sort_keyed(purr_list *l, const uint32_t size, bool (*key)(const void *ctx, const void *a, uint64_t *key),
                          bool (*before)(const void *ctx, const void *a, const void *b), const void *ctx, const bool ties)
{
    const uint32_t n = (uint32_t)purr_list_count(*l);
    if (n < 2) return;
    bool copied;
    char *flat = sort_begin(l, size, &copied);
    // The elements' room, then the keys', twice
    const size_t elements = ((size_t)n * size + 7u) & ~(size_t)7u;
    const uint64_t mark = purr_scratch_mark();
    char *temp = purr_scratch_memory(elements + (size_t)n * 2u * sizeof(sort_key));
    sort_key *keys = (sort_key *)(void *)(temp + elements);
    const uint64_t called = purr_scratch_mark();
    bool ordered = true, sorted = true;
    for (uint32_t i = 0; i < n && ordered; i++) {
        ordered = key(ctx, flat + (size_t)i * size, &keys[i].key);
        keys[i].from = i;
        if (i && keys[i].key < keys[i - 1].key) sorted = false;
    }
    if (!ordered) {
        merge_sort(flat, temp, n, size, before, ctx);
    } else {
        if (!sorted) {
            keys = sort_keys(keys, keys + n, n);
            for (uint32_t i = 0; i < n; i++) memcpy(temp + (size_t)i * size, flat + (size_t)keys[i].from * size, size);
            memcpy(flat, temp, (size_t)n * size);
        }
        for (uint32_t i = 0; ties && i < n;) {
            uint32_t end = i + 1;
            while (end < n && keys[end].key == keys[i].key) end++;
            if (end - i > 1) merge_sort(flat + (size_t)i * size, temp, end - i, size, before, ctx);
            i = end;
        }
    }
    purr_scratch_reset_called(mark, called);
    purr_list_unflatten(*l, flat, size, true, copied);
}

typedef struct text_sort {
    const purr_str *texts; // By where each element was
    int fold;
    bool down;
    bool ties;
} text_sort;

enum { TEXT_FEW = 8 }; // Fewer texts are compared sooner than their keys are made
enum { TEXT_DEPTH = 32 }; // Texts that part a few at a time, further and further in, are left to the comparison past it

// Keys put in the order of their texts, which are the same up to `from`. In the end keys that are equal, side by side,
// are elements for the comparison to order: every other has its own place's number.
static void order_texts(const text_sort *t, sort_key *keys, sort_key *room, const uint32_t n, const uint32_t place, int32_t from, const int depth)
{
    // What all of them share is skipped, then the next eight bytes order them
    const purr_str first = t->texts[keys[0].from];
    int32_t shared = first.bytes, longest = first.bytes;
    for (uint32_t i = 1; i < n; i++) {
        const purr_str text = t->texts[keys[i].from];
        const purr_str so_far = {first.ptr, shared, shared};
        shared = purr_str_same_until(so_far, text, from, t->fold);
        if (text.bytes > longest) longest = text.bytes;
    }
    if (shared == longest || depth == TEXT_DEPTH) { // All one text, in the order they came, or too far in
        const bool ask = depth == TEXT_DEPTH || t->ties;
        for (uint32_t i = 0; i < n; i++) keys[i].key = place + (ask ? 0u : i);
        return;
    }
    from = shared;
    for (uint32_t i = 0; i < n; i++) {
        const uint64_t key = purr_str_sort_bytes(t->texts[keys[i].from], from, t->fold);
        keys[i].key = t->down ? ~key : key;
    }
    const sort_key *sorted = sort_keys(keys, room, n);
    if (sorted != keys) memcpy(keys, sorted, (size_t)n * sizeof *keys);
    for (uint32_t i = 0; i < n;) {
        uint32_t end = i + 1;
        const int32_t bytes = t->texts[keys[i].from].bytes;
        bool past = bytes - from > 8, same = !past; // Every one of them goes on; or ends, at the same place
        for (; end < n && keys[end].key == keys[i].key; end++) {
            const int32_t other = t->texts[keys[end].from].bytes;
            past &= other - from > 8;
            same &= other == bytes;
        }
        if (end - i == 1) {
            keys[i].key = place + i;
        } else if (past) {
            order_texts(t, keys + i, room + i, end - i, place + i, from + 8, depth + 1);
        } else { // The same text; or one ends where another has a zero byte, which the comparison tells
            const bool ask = !same || t->ties;
            for (uint32_t k = i; k < end; k++) keys[k].key = place + (ask ? i : k);
        }
        i = end;
    }
}

void purr_list_sort_text(purr_list *l, const uint32_t size, void (*key)(const void *ctx, const void *a, purr_str *key),
                         bool (*before)(const void *ctx, const void *a, const void *b), const void *ctx, const int fold,
                         const bool down, const bool ties)
{
    const uint32_t n = (uint32_t)purr_list_count(*l);
    if (n < TEXT_FEW) {
        purr_list_sort(l, size, before, ctx);
        return;
    }
    bool copied;
    char *flat = sort_begin(l, size, &copied);
    const uint64_t mark = purr_scratch_mark();
    char *temp = purr_scratch_memory((size_t)n * size);
    purr_str *texts = purr_scratch_memory((size_t)n * sizeof *texts);
    sort_key *keys = purr_scratch_memory((size_t)n * 2u * sizeof *keys);
    const uint64_t called = purr_scratch_mark();
    for (uint32_t i = 0; i < n; i++) {
        key(ctx, flat + (size_t)i * size, &texts[i]);
        keys[i].from = i;
    }
    const text_sort t = {texts, fold, down, ties};
    order_texts(&t, keys, keys + n, n, 0u, 0, 0);
    for (uint32_t i = 0; i < n; i++) memcpy(temp + (size_t)i * size, flat + (size_t)keys[i].from * size, size);
    memcpy(flat, temp, (size_t)n * size);
    for (uint32_t i = 0; i < n;) {
        uint32_t end = i + 1;
        while (end < n && keys[end].key == keys[i].key) end++;
        if (end - i > 1) merge_sort(flat + (size_t)i * size, temp, end - i, size, before, ctx);
        i = end;
    }
    purr_scratch_reset_called(mark, called);
    purr_list_unflatten(*l, flat, size, true, copied);
}

// The copy C gets of a list in chunks is megabytes, and so is the room C
// fills for a list it makes (purr_list_out_room). A list that goes to C every
// tick would have them allocated, and their pages faulted in, every tick. So
// the last one is kept for the next call, whichever thread makes it: taken
// out while it's in use, so two calls at once each have their own. Each says
// how much room it has in the bytes before it, as the one that's kept isn't
// always the last one made.
#define FLAT_HEAD 16u // As malloc aligns: what follows is aligned for any element

static _Atomic(char *) flat_kept;

static void flat_free(char *flat)
{
    if (flat) free(flat - FLAT_HEAD);
}

static char *flat_take(const size_t room)
{
    char *kept = atomic_exchange(&flat_kept, NULL);
    if (kept) {
        purr_memory_sync(); // Another thread may have made it
        size_t has;
        memcpy(&has, kept - FLAT_HEAD, sizeof has);
        if (has >= room) return kept;
        flat_free(kept);
    }
    char *made = purr_alloc(FLAT_HEAD + room);
    memcpy(made, &room, sizeof room);
    return made + FLAT_HEAD;
}

static void flat_give(char *flat)
{
    flat_free(atomic_exchange(&flat_kept, flat));
}

static size_t flat_room(const char *flat)
{
    size_t has;
    memcpy(&has, flat - FLAT_HEAD, sizeof has);
    return has;
}

// Where the `n` elements from `i` on go, which are side by side (see `run`)
// and about to be written over, all of them. A chunk a snapshot shares is
// made the list's own without the ones at its start: megabytes a tick, for a
// big list C fills, that would be copied only to be replaced.
static char *run_over(const purr_list l, const uint32_t i, const uint32_t n, const uint32_t size)
{
    purr_heap *heap = purr_handle_where(l.at) == PURR_IN_SCRATCH ? NULL : purr_heap_of(purr_handle_where(l.at));
    const purr_block *b = purr_block_at(l.at);
    uint32_t place = 0;
    const uint64_t chunk = heap && (b->b & PURR_LIST_CHUNKED) ? purr_list_chunk(b, i, size, &place) : 0;
    if (!chunk || place) return purr_list_at_mut(l, (int32_t)i, size);
    return (char *)(purr_heap_write_over(heap, chunk, n * size) + 1);
}

// Writes `count` elements side by side over a list's from `first` on, which it
// has, run by run. Of a world's list, only the runs that differ: a chunk
// that's written becomes the world's own and is hashed again, which one
// that's as it was needn't be, so what a snapshot shares of the list stays
// shared.
static void put_elements_at(const purr_list l, const uint32_t first, const char *from, const uint32_t count, const uint32_t size)
{
    const bool compare = purr_handle_where(l.at) != PURR_IN_SCRATCH;
    for (uint32_t i = 0; i < count;) {
        uint32_t n;
        const char *as_it_was = run(l, first + i, size, false, &n); // First: it says how many
        if (n > count - i) n = count - i;
        const char *mine = from + (size_t)i * size;
        if (!compare || !purr_same_bytes(as_it_was, mine, (size_t)n * size)) {
            memcpy(run_over(l, first + i, n, size), mine, (size_t)n * size);
        }
        i += n;
    }
}

static void put_elements(const purr_list l, const char *from, const uint32_t count, const uint32_t size)
{
    put_elements_at(l, 0, from, count, size);
}

void *purr_list_flatten(const purr_list l, const uint32_t size, const bool changes, bool *copied)
{
    *copied = false;
    const purr_block *b = purr_block_at(l.at);
    if (!b || !b->a) return NULL;
    if (!(b->b & PURR_LIST_CHUNKED)) return changes ? purr_list_at_mut(l, 0, size) : purr_list_at(l, 0, size);
    char *flat = flat_take((size_t)b->a * size);
    for (uint32_t i = 0; i < b->a;) {
        uint32_t n;
        const char *at = run(l, i, size, false, &n);
        memcpy(flat + (size_t)i * size, at, (size_t)n * size);
        i += n;
    }
    *copied = true;
    return flat;
}

void purr_list_unflatten(const purr_list l, void *flat, const uint32_t size, const bool changes, const bool copied)
{
    if (!copied) return;
    if (changes) put_elements(l, flat, (uint32_t)purr_list_count(l), size); // Chunk by chunk, and only the ones C changed
    flat_give(flat);
}

void purr_list_out_begin(purr_list_out *out, const uint32_t size)
{
    *out = (purr_list_out){.size = size};
}

void *purr_list_out_room(purr_list_out *out, const uint32_t count)
{
    if (out->room) flat_give(out->room); // The next take's, when it's big enough
    out->room = NULL;
    out->asked = 0;
    out->count = 0;
    out->keeps = false;
    out->parts_count = 0;
    const uint64_t bytes = (uint64_t)count * out->size;
    if (!count || count > INT32_MAX || bytes > SIZE_MAX) return NULL; // More than a list holds, or memory does
    out->room = flat_take((size_t)bytes);
    out->asked = count;
    return out->room;
}

void purr_list_out_count(purr_list_out *out, const uint32_t count)
{
    if (out->keeps) out->count = count; // No room it would be within
    else out->count = count < out->asked ? count : out->asked;
}

void purr_list_out_keep(purr_list_out *out, const uint32_t count)
{
    if (out->room) flat_give(out->room);
    out->room = NULL;
    out->asked = 0;
    out->count = count;
    out->keeps = true;
    out->parts_count = 0;
}

void purr_list_out_part(purr_list_out *out, const uint32_t first, const void *elements, const uint32_t count)
{
    if (!out->keeps || !elements || !count) return;
    const size_t room = out->parts ? flat_room((const char *)out->parts) / sizeof *out->parts : 0u;
    if (out->parts_count == room) { // As the room C fills: memory kept from one call to the next
        const size_t more = room ? 2u * room : 64u;
        purr_list_part *grown = (purr_list_part *)(void *)flat_take(more * sizeof *grown);
        if (out->parts) {
            memcpy(grown, out->parts, (size_t)out->parts_count * sizeof *grown);
            flat_give((char *)out->parts);
        }
        out->parts = grown;
    }
    out->parts[out->parts_count++] = (purr_list_part){first, count, elements};
}

// A list that keeps what it holds: as long as C said, with C's parts written
// over it, each compared with the elements it goes over.
static void keep_with_parts(const purr_list_out *out, purr_list *l, const uint32_t where)
{
    const uint32_t size = out->size;
    // More than a list holds: it stays as long as it is
    if (out->count <= INT32_MAX) purr_list_resize(l, (int32_t)out->count, size, where);
    // Another's block, which stays as it is: one of its own, with what that one holds
    if (l->at && !own_block(*l, where) && !reserve(l, 0, size, where)) return;
    const uint32_t has = (uint32_t)purr_list_count(*l);
    for (uint32_t k = 0; k < out->parts_count; k++) {
        const purr_list_part *part = &out->parts[k];
        if (part->first >= has) continue;
        const uint32_t n = part->count < has - part->first ? part->count : has - part->first;
        put_elements_at(*l, part->first, part->elements, n, size);
    }
}

void purr_list_out_end(purr_list_out *out, purr_list *l, const uint32_t where)
{
    if (out->keeps) {
        keep_with_parts(out, l, where);
    } else {
        if (l->at && !own_block(*l, where)) purr_list_release(l, where);
        const uint32_t had = (uint32_t)purr_list_count(*l);
        uint32_t count = out->count;
        if (count < had) {
            cut(l, count, out->size, where);
        } else if (count > had) {
            if (reserve(l, count - had, out->size, where)) purr_block_write(l->at)->a = count;
            else count = had;
        }
        if (count) put_elements(*l, out->room, count, out->size);
    }
    if (out->parts) flat_give((char *)out->parts);
    if (out->room) flat_give(out->room);
    *out = (purr_list_out){0};
}

// Parallel loops (see purr/list.h)

// `b` is above 0.
static int32_t floor_div(const int32_t a, const int32_t b)
{
    return a / b - (a % b != 0 && a < 0 ? 1 : 0);
}

// Element `i` of a world's list, to read, and how many elements from it sit
// side by side (to the end of its chunk, or of the list).
static const uint8_t *list_run(const purr_list l, const int32_t i, const uint32_t size, int32_t *run)
{
    const uint8_t *at = purr_list_at(l, i, size);
    const purr_block *b = purr_heap_block(purr_heap_of(purr_handle_where(l.at)), OFFSET(l.at));
    *run = (int32_t)b->a - i;
    if (b->b & PURR_LIST_CHUNKED) {
        const uint32_t per = PURR_LIST_CHUNK / size;
        const int32_t in_chunk = (int32_t)(per - (uint32_t)i % per);
        if (in_chunk < *run) *run = in_chunk;
    }
    return at;
}

// Steps to a task: at most 16, and as few as come to this much of purrc's
// work (a microsecond or so), so a task's setup is little beside its steps.
#define LIST_TASK_WORK 4096u
#define LIST_TASK_STEPS 16

void purr_par_list_begin(purr_par_list *l, purr_list *list, const uint32_t size, const int32_t block, const int32_t offset,
                         const uint64_t cost)
{
    *l = (purr_par_list){.list = list, .size = size, .block = block > 0 ? block : 1};
    // Blocks start at the offset plus any multiple of their size, so an
    // offset, which is any int a game says, is as good as what's left of it
    // by that size: from 0 up to a block, which nothing below overflows with
    l->offset = (int32_t)((int64_t)offset - (int64_t)floor_div(offset, l->block) * l->block);
    const int32_t count = purr_list_count(*list);
    l->lo = 0;                                                       // The first block from 0 on...
    l->hi = floor_div(count - l->offset - l->block, l->block) + 1; // ...and past the last one wholly inside
    if (!list->at || l->hi <= l->lo) return;
    purr_list_prepare(list, size, purr_handle_where(list->at));
    if (!purr_heap_of(purr_handle_where(list->at))) return;
    // Up to 1024 tasks of 16 blocks or more where steps take little, so they
    // aren't swamped by their tasks, and of fewer where each takes long, down
    // to one, so that a few dozen of them still go to every thread
    const int64_t blocks = (int64_t)l->hi - l->lo;
    const uint64_t step = cost ? cost : 1u;
    const uint64_t fewest = step >= LIST_TASK_WORK ? 1u : (LIST_TASK_WORK + step - 1u) / step;
    const int32_t least = fewest < LIST_TASK_STEPS ? (int32_t)fewest : LIST_TASK_STEPS;
    l->per_task = (int32_t)((blocks + 1023) / 1024);
    if (l->per_task < least) l->per_task = least;
    l->tasks = (uint32_t)((blocks + l->per_task - 1) / l->per_task);
    l->steps = (uint64_t)blocks;
    l->copies = purr_alloc_zeroed(l->tasks, sizeof *l->copies);
}

void *purr_par_list_task(purr_par_list *l, const uint32_t task, int32_t *from, int32_t *to)
{
    *from = l->lo + (int32_t)task * l->per_task;
    *to = *from + l->per_task < l->hi ? *from + l->per_task : l->hi;
    const int32_t first = l->offset + *from * l->block;
    const int32_t count = (*to - *from) * l->block;
    const size_t bytes = (size_t)count * l->size;
    uint8_t *copy = purr_alloc(l->apart ? bytes * 2u : bytes);
    int32_t here = count; // Of them, those the list still has: a step may have taken some out by another name
    if (l->apart) {
        const int32_t left = purr_list_count(*l->list) - first;
        if (here > left) here = left > 0 ? left : 0;
        memset(copy + (size_t)here * l->size, 0, (size_t)(count - here) * l->size);
    }
    for (int32_t i = 0; i < here;) {
        int32_t run;
        const uint8_t *now = list_run(*l->list, first + i, l->size, &run);
        if (run > here - i) run = here - i;
        memcpy(copy + (size_t)i * l->size, now, (size_t)run * l->size);
        i += run;
    }
    if (l->apart) memcpy(copy + bytes, copy, bytes); // What they were, to tell which the steps write
    l->copies[task] = copy;
    return copy;
}

int32_t purr_par_list_next(const purr_par_list *l, const int32_t at)
{
    const int32_t each = l->per_task * l->block, had = l->tasks ? l->offset + (l->hi - l->lo) * l->block : 0;
    const int32_t now = purr_list_count(*l->list), end = now < had ? now : had;
    for (int32_t i = at < l->offset ? l->offset : at + 1; i < end; i++) {
        const uint32_t task = (uint32_t)((i - l->offset) / each);
        const uint8_t *copy = l->copies[task];
        if (!copy) continue;
        const int32_t blocks = l->hi - l->lo - (int32_t)task * l->per_task;
        const size_t bytes = (size_t)(blocks < l->per_task ? blocks : l->per_task) * (size_t)l->block * l->size;
        const uint8_t *mine = copy + (size_t)((i - l->offset) % each) * l->size;
        if (memcmp(mine, mine + bytes, l->size) != 0) return i;
    }
    return -1;
}

const void *purr_par_list_made(const purr_par_list *l, const int32_t at)
{
    const int32_t each = l->per_task * l->block;
    return l->copies[(at - l->offset) / each] + (size_t)((at - l->offset) % each) * l->size;
}

void purr_par_list_end(purr_par_list *l)
{
    purr_memory_sync(); // What the steps made on other threads
    for (uint32_t task = 0; task < l->tasks; task++) {
        uint8_t *copy = l->copies[task];
        if (!copy) continue;
        if (l->apart) { // purr_par_list_next has said what they changed
            free(copy);
            continue;
        }
        const int32_t from = l->lo + (int32_t)task * l->per_task;
        const int32_t to = from + l->per_task < l->hi ? from + l->per_task : l->hi;
        const int32_t first = l->offset + from * l->block;
        const int32_t count = (to - from) * l->block;
        for (int32_t i = 0; i < count;) { // Run by run: a chunk nothing changed stays as it is
            int32_t run;
            const uint8_t *now = list_run(*l->list, first + i, l->size, &run);
            if (run > count - i) run = count - i;
            const uint8_t *mine = copy + (size_t)i * l->size;
            if (!purr_same_bytes(now, mine, (size_t)run * l->size)) {
                memcpy(purr_list_at_mut(*l->list, first + i, l->size), mine, (size_t)run * l->size);
            }
            i += run;
        }
        free(copy);
    }
    free(l->copies);
    l->copies = NULL;
}
