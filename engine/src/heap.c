#include "purr/heap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "asset_store.h"
#include "delta_asset.h"
#include "purr/intake.h"

// See purr/heap.h.

#define PAGE (1u << PURR_HEAP_PAGE_SHIFT)

// ---------------------------------------------------------------------------
// The heaps this thread's code may change

#ifdef PURR_HEAP_CHECKS
static PURR_THREAD_LOCAL const uint16_t *allowed_ids;
static PURR_THREAD_LOCAL uint32_t allowed_count;
static PURR_THREAD_LOCAL const purr_heaps *purr_world_heaps_checked; // The world whose heaps they are, to name one
static PURR_THREAD_LOCAL const char *allowed_who;

// Ends the program when this thread's code isn't allowed to change `h`: a
// system changed the text or lists of an owner the schedule doesn't know it
// changes, which another system may be changing at the same time.
static void check_allowed(const purr_heap *h)
{
    if (!allowed_who) return;
    if (h->base) h = h->base; // A run's heap is its owner's
    // Which heap: its id among the system's world's. Another world's (a
    // worker's own, a snapshot being read) is none of the schedule's
    int id = -1;
    const purr_heaps *match = purr_world_heaps_checked;
    // (Another thread may be making them: purr_heaps_make)
    const purr_heap *all = match ? __atomic_load_n(&match->all, __ATOMIC_ACQUIRE) : NULL;
    for (uint32_t slot = 0; all && slot < purr_heap_count; slot++) {
        if (h == &all[slot]) id = purr_heap_ids[slot];
    }
    if (id < 0) return;
    for (uint32_t i = 0; i < allowed_count; i++) {
        if (allowed_ids[i] == id) return;
    }
    fprintf(stderr, "purr: the system '%s' changed the heap with id %d, which belongs to other systems that can run at the "
                    "same time (PURR_HEAP_CHECKS)\n", allowed_who, id);
    abort();
}
#else
#define check_allowed(h) ((void)(h))
#endif

void purr_heaps_allow(const purr_heaps *match, const uint16_t *ids, const uint32_t count, const char *who)
{
#ifdef PURR_HEAP_CHECKS
    purr_world_heaps_checked = match;
    allowed_ids = ids;
    allowed_count = count;
    allowed_who = who;
#else
    (void)match;
    (void)ids;
    (void)count;
    (void)who;
#endif
}

// The references a heap has to `p`: one for each of its places.
static uint32_t places(const purr_page *p)
{
    return p->size > PAGE ? p->size >> PURR_HEAP_PAGE_SHIFT : 1u;
}


// ---------------------------------------------------------------------------
// Places (purr/heap.h)

#define SMALL PURR_HEAP_SMALL
#define ROWS PURR_HEAP_ROWS
#define ROW_FREE 0u // The index's row of free places; a class's pages with a block to spare are row 1 + class
// Beside its class in a free block's link: what no block handed out or released has there, as a class is below
// PURR_HEAP_CLASSES, so a block freed already is never freed again
#define FREE_MARK 0x80u

// A class's blocks in a page of their own, and whether a place's kind is a class's page.
static uint32_t per_page(const uint32_t c)
{
    return PAGE >> (c + 4u);
}

static bool is_class(const uint32_t kind)
{
    return kind - 1u < SMALL;
}

// The places from `at` that what's there takes: a block's own page's, or one.
static uint32_t span(const purr_heap *h, const uint32_t at)
{
    return h->place[at].kind == PURR_PLACE_BLOCK ? 1u << h->place[at].shift : 1u;
}

// The bytes in use of the page at `at` (purr_heap_page_used), by its place alone.
static uint32_t used_at(const purr_heap *h, const uint32_t at)
{
    const purr_heap_place pl = h->place[at];
    return is_class(pl.kind) ? (uint32_t)pl.made << (pl.kind + 3u) : span(h, at) << PURR_HEAP_PAGE_SHIFT;
}

// The page at `at` of `h` (NULL: none) where one starts there, else NULL.
static purr_page *page_at(const purr_heap *h, const uint32_t at)
{
    if (!h || at >= h->pages) return NULL;
    purr_page *p = h->page[at];
    return p && p->first == at ? p : NULL;
}

static void set_pages(purr_heap *h, const uint32_t pages)
{
    __atomic_store_n(&h->pages, pages, __ATOMIC_RELAXED); // Read by other runs' threads (purr_heap_has)
}

// The index (purr_heap.index): a word for each 64 places in each row.
static uint32_t groups(const uint32_t count)
{
    return (count + 63u) / 64u;
}

static uint64_t *word_of(purr_heap *h, const uint32_t row, const uint32_t at)
{
    return &h->index[(size_t)(at >> 6) * ROWS + row];
}

// The lowest place from `from` on in `row`, or 0.
static uint32_t marked_from(const purr_heap *h, const uint32_t row, const uint32_t from)
{
    const uint32_t end = groups(h->pages);
    for (uint32_t g = from >> 6; g < end; g++) {
        uint64_t w = h->index[(size_t)g * ROWS + row];
        if (g == from >> 6) w &= ~UINT64_C(0) << (from & 63u);
        if (w) return g << 6 | (uint32_t)__builtin_ctzll(w);
    }
    return 0;
}

static void mark(purr_heap *h, const uint32_t row, const uint32_t at)
{
    *word_of(h, row, at) |= UINT64_C(1) << (at & 63u);
    if (!h->low[row] || at < h->low[row]) h->low[row] = at;
}

static void unmark(purr_heap *h, const uint32_t row, const uint32_t at)
{
    *word_of(h, row, at) &= ~(UINT64_C(1) << (at & 63u));
    if (h->low[row] == at) h->low[row] = marked_from(h, row, at + 1u);
}

// The index again from the places, for a heap read from bytes.
static void index_places(purr_heap *h)
{
    memset(h->low, 0, sizeof h->low);
    if (!h->pages) return;
    memset(h->index, 0, (size_t)groups(h->pages) * ROWS * sizeof *h->index);
    for (uint32_t i = 1; i < h->pages; i++) {
        const purr_heap_place pl = h->place[i];
        if (pl.kind == PURR_PLACE_FREE) mark(h, ROW_FREE, i);
        else if (is_class(pl.kind) && pl.out < per_page(pl.kind - 1u)) mark(h, pl.kind, i);
    }
}

// What's at each place holds together, as it does in any heap: false for places that came as bytes and aren't a
// heap's. The bytes of its blocks handed out, in `taken`.
static bool places_hold(const purr_heap_place *place, const uint32_t pages, uint64_t *taken)
{
    *taken = 0;
    if (!pages) return true;
    const purr_heap_place none = {0};
    if (pages < 2u || memcmp(&place[0], &none, sizeof none) != 0 || place[pages - 1u].kind == PURR_PLACE_FREE) return false;
    for (uint32_t i = 1; i < pages; i++) {
        const purr_heap_place pl = place[i];
        if (pl.kind == PURR_PLACE_FREE) {
            if (memcmp(&pl, &none, sizeof none) != 0) return false;
        } else if (is_class(pl.kind)) {
            const uint32_t c = pl.kind - 1u;
            if (pl.shift || pl.made > per_page(c) || !pl.out || pl.out > pl.made || pl.free > pl.made
                || (pl.free == 0) != (pl.out == pl.made)) {
                return false;
            }
            *taken += (uint64_t)pl.out << (c + 4u);
        } else if (pl.kind == PURR_PLACE_BLOCK) {
            if (pl.shift >= PURR_HEAP_CLASSES - SMALL || pl.made || pl.free || pl.out) return false;
            const uint32_t count = 1u << pl.shift;
            if (count > pages - i) return false;
            for (uint32_t k = 1; k < count; k++) {
                const purr_heap_place more = {PURR_PLACE_MORE, pl.shift, 0, 0, 0};
                if (memcmp(&place[i + k], &more, sizeof more) != 0) return false;
            }
            *taken += (uint64_t)PAGE << pl.shift;
            i += count - 1u;
        } else {
            return false;
        }
    }
    return true;
}

// Whether `block` is where a block of `h` starts, handed out or released: in a class's page among the blocks it
// has made, or a block's own page.
static bool block_starts(const purr_heap *h, const uint64_t block)
{
    if (!block || block >> PURR_HEAP_PAGE_SHIFT >= h->pages) return false;
    const purr_heap_place pl = h->place[block >> PURR_HEAP_PAGE_SHIFT];
    if (pl.kind == PURR_PLACE_BLOCK) return !(block & (PAGE - 1u));
    if (!is_class(pl.kind)) return false;
    const uint32_t shift = pl.kind + 3u;
    return !(block & ((UINT64_C(1) << shift) - 1u)) && (uint32_t)(block & (PAGE - 1u)) >> shift < pl.made;
}

// The next of a page's free blocks after the one at `index` (as 1 + its number, 0 for none), or past `made` for a
// link that isn't one.
static uint32_t free_after(const purr_page *p, const uint32_t index, const uint32_t shift, const uint32_t made)
{
    const purr_block *b = (const purr_block *)(const void *)((const uint8_t *)purr_page_data(p) + ((size_t)index << shift));
    const uint64_t next = purr_block_next(b);
    return next > made || purr_block_class(b) != ((shift - 4u) | FREE_MARK) ? made + 1u : (uint32_t)next;
}

// Each page's free blocks, and the blocks waiting to be freed, hold together: false for a heap that came as bytes
// and isn't one.
static bool chains_hold(const purr_heap *h)
{
    for (uint32_t i = 1; i < h->pages; i += span(h, i)) {
        const purr_heap_place pl = h->place[i];
        if (!is_class(pl.kind)) continue;
        // Exactly as many as aren't handed out, the last linking none: so none twice
        uint32_t next = pl.free;
        for (uint32_t left = pl.made - pl.out; left; left--) {
            if (!next || next > pl.made) return false;
            next = free_after(h->page[i], next - 1u, pl.kind + 3u, pl.made);
        }
        if (next) return false;
    }
    uint64_t left = h->taken / 16u + 1u; // More than there are blocks: a list that goes round
    for (uint64_t at = h->pending; at; at = purr_block_next(purr_heap_block(h, at))) {
        if (!left-- || !block_starts(h, at) || purr_block_class(purr_heap_block(h, at)) >= PURR_HEAP_CLASSES) return false;
    }
    return true;
}

bool purr_heap_handed_out(const purr_heap *h, const uint64_t block, const uint32_t size_class)
{
    if (size_class >= SMALL || !block_starts(h, block)) return false;
    const uint32_t at = (uint32_t)(block >> PURR_HEAP_PAGE_SHIFT);
    const purr_heap_place pl = h->place[at];
    if (pl.kind != 1u + size_class) return false;
    const uint32_t shift = size_class + 4u, index = (uint32_t)(block & (PAGE - 1u)) >> shift;
    uint32_t next = pl.free;
    for (uint32_t left = pl.made - pl.out; left && next && next <= pl.made; left--) {
        if (next - 1u == index) return false;
        next = free_after(h->page[at], next - 1u, shift, pl.made);
    }
    return true;
}
// ---------------------------------------------------------------------------
// A heap in runs (purr/heap.h)

PURR_THREAD_LOCAL uint32_t purr_heap_run_where;
static PURR_THREAD_LOCAL bool in_runs; // This thread is on a run of a system whose runs may be on other threads

// An asset list's lease to give up when the runs join.
typedef struct purr_heap_later {
    purr_heap *home;
    uint64_t block;
    uint8_t id[32];
} purr_heap_later;

// A block of a run's heap, as a run's `held` lists it: the run above its offset. No heap has places that far.
#define AWAY_RUN_SHIFT 48u

static uint32_t run_now(void)
{
    return purr_heap_run_where >> PURR_WHERE_RUN_SHIFT;
}

uint32_t purr_heap_run_enter(const uint32_t run)
{
    const uint32_t was = purr_heap_run_where | (in_runs ? 1u : 0u);
    purr_heap_run_where = (run & (PURR_HEAP_RUNS - 1u)) << PURR_WHERE_RUN_SHIFT;
    in_runs = true;
    return was;
}

void purr_heap_run_leave(const uint32_t was)
{
    purr_heap_run_where = was & ~1u;
    in_runs = was & 1u;
}

static purr_heap *runs_make(purr_heap *base);

purr_heap *purr_heap_run_of(purr_heap *base, const uint32_t run)
{
    const uint32_t which = run & (PURR_HEAP_RUNS - 1u);
    if (!which) return base;
    purr_heap *runs = __atomic_load_n(&base->runs, __ATOMIC_ACQUIRE);
    if (!runs) runs = runs_make(base);
    return runs + (which - 1u);
}

static purr_heap *runs_make(purr_heap *base)
{
    purr_heap *runs = __atomic_load_n(&base->runs, __ATOMIC_ACQUIRE);
    if (runs) return runs;
    purr_heap_use(base);
    purr_heap *made = purr_alloc_zeroed(PURR_HEAP_RUNS - 1u, sizeof *made);
    for (uint32_t i = 0; i < PURR_HEAP_RUNS - 1u; i++) {
        made[i].base = base;
        made[i].run = i + 1u;
    }
    if (__atomic_compare_exchange_n(&base->runs, &runs, made, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return made;
    free(made); // Another thread's are the heap's
    return runs;
}

// The heap of run `run` of the owner `h` is one of.
static purr_heap *run_of(purr_heap *h, const uint32_t run)
{
    purr_heap *base = h->base ? h->base : h;
    return run ? purr_heap_run_of(base, run) : base;
}

// ...where there is one: NULL for a run whose heap was never made.
static purr_heap *run_made(const purr_heap *base, const uint32_t run)
{
    if (!base || !run) return (purr_heap *)(uintptr_t)base;
    purr_heap *runs = __atomic_load_n(&base->runs, __ATOMIC_ACQUIRE);
    return runs ? runs + (run - 1u) : NULL;
}

bool purr_heap_away(const purr_heap *h)
{
    return in_runs && h->run != run_now();
}

static void relax(void)
{
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#endif
}

// A heap's page table is one thread's to change at a time while runs are on threads: a page given a copy of
// its own by whichever run writes it first, and the table grown by the run whose heap it is.
static void lock(purr_heap *h)
{
    while (__atomic_exchange_n(&h->lock, 1u, __ATOMIC_ACQUIRE)) {
        while (__atomic_load_n(&h->lock, __ATOMIC_RELAXED)) relax();
    }
}

static void unlock(purr_heap *h)
{
    __atomic_store_n(&h->lock, 0u, __ATOMIC_RELEASE);
}

// A page of `h` is about to be replaced with a copy: counted in `moves` before the copy goes in the table. The
// copy is put there with a release store, and code finds a page with an acquire load (purr_heap_block,
// purr_heap_write), so a thread that finds the copy then reads `moves` as counted, or later. A cache (a grid's
// chunk, purr/grid.h; a list's block, purr/list.h) reads `moves` before it finds its block and holds while that
// hasn't changed, so the order is what keeps it from holding a pointer into the old page: a thread that took
// `moves` and then the old page, and has since found the copy itself (writing its own row's grid through another
// function's cache, say), reads `moves` changed and finds its block again, where with the count after the store
// it could read it unchanged and go on reading the old page, without the write. A count is a relaxed RMW, as
// every reader's is a relaxed load: the release store after it is what orders it.
static void moved(purr_heap *h)
{
    __atomic_add_fetch(&h->moves, 1u, __ATOMIC_RELAXED);
}

// A block of a page a snapshot shares, to change, while runs are on threads: the page is replaced with a copy,
// by this thread or by another that got there first. The page it replaces keeps the heap's references until the
// runs join: another thread may have read it from the table a moment ago, and would take it for the heap's own
// if a snapshot's were the only ones left.
static purr_block *write_shared_in_runs(purr_heap *h, const uint64_t block)
{
    const uint64_t place = block >> PURR_HEAP_PAGE_SHIFT;
    for (;;) {
        purr_page *const *pages = __atomic_load_n(&h->page, __ATOMIC_ACQUIRE);
        purr_page *p = __atomic_load_n(&pages[place], __ATOMIC_ACQUIRE);
        if (purr_page_refs(p) == places(p)) {
            purr_heap_wrote(p, block);
            break;
        }
        // Whole: how much of it is in use is the heap's own run's thread's to know (its places), which may be
        // handing out blocks of it meanwhile, into the page it's copying first too
        purr_page *copy = purr_page_copy(p, places(p), p->size);
        lock(h);
        const bool mine = h->page[place] == p;
        if (mine) {
            moved(h); // Before the copy is in the table (moved)
            for (uint32_t k = 0; k < places(copy); k++) __atomic_store_n(&h->page[copy->first + k], copy, __ATOMIC_RELEASE);
            if (h->retired_count == h->retired_room) {
                const uint32_t room = h->retired_room ? h->retired_room * 2u : 16u;
                h->retired = purr_realloc(h->retired, h->retired_room * sizeof *h->retired, room * sizeof *h->retired);
                h->retired_room = room;
            }
            h->retired[h->retired_count++] = p;
        }
        unlock(h);
        if (mine) {
            purr_heap_wrote(copy, block);
            break;
        }
        copy->refs = 0;
        purr_page_give(copy); // Another thread's copy is the heap's
    }
    return purr_heap_block(h, block);
}

// Bytes of `p` in use (purr_heap_page_used).
static uint32_t in_use(const purr_heap *h, const purr_page *p)
{
    return purr_heap_page_used(h, p);
}

// A bigger page table, which takes the old one's place as a whole. The old
// one stays, linked from page[-1], for code on other threads still reading it,
// until purr_heap_settle. What's at each place, and the index, grow with it.
static void make_room(purr_heap *h, const uint32_t count)
{
    if (count <= h->room) return;
    purr_heap_use(h);
    uint32_t room = h->room ? h->room : 4u;
    while (room < count) room = room > UINT32_MAX / 2u ? UINT32_MAX : room * 2u;
    purr_page **base = purr_alloc_zeroed((size_t)room + 1u, sizeof *base);
    purr_page **grown = base + 1;
    if (h->room) memcpy(grown, h->page, h->room * sizeof *grown);
    base[0] = h->page ? (purr_page *)(void *)(h->page - 1) : NULL;
    __atomic_store_n(&h->page, grown, __ATOMIC_RELEASE);
    h->place = purr_realloc(h->place, h->room * sizeof *h->place, (size_t)room * sizeof *h->place);
    memset(h->place + h->room, 0, (size_t)(room - h->room) * sizeof *h->place);
    const size_t had = (size_t)groups(h->room) * ROWS, has = (size_t)groups(room) * ROWS;
    h->index = purr_realloc(h->index, had * sizeof *h->index, has * sizeof *h->index);
    memset(h->index + had, 0, (has - had) * sizeof *h->index);
    h->room = room;
}

// `p` (or NULL) at `count` places from `at`, as code on other threads reads them.
static void put_pages(purr_heap *h, const uint32_t at, const uint32_t count, purr_page *p)
{
    for (uint32_t k = 0; k < count; k++) __atomic_store_n(&h->page[at + k], p, __ATOMIC_RELEASE);
}

// A page for `count` places: one of a place dropped, zeroed, where there's one of that size, else a new one.
static purr_page *new_page(purr_heap *h, const uint32_t count, const bool zero)
{
    const uint32_t size = count << PURR_HEAP_PAGE_SHIFT;
    for (uint32_t i = h->dropped_count; count == 1u && i-- > 0;) {
        purr_page *p = h->dropped[i];
        if (p->size != size) continue;
        h->dropped[i] = h->dropped[--h->dropped_count];
        if (zero) memset(purr_page_data(p), 0, size);
        purr_page_dirty(p);
        p->refs = count;
        return p;
    }
    purr_page *p = zero ? purr_page_new(size) : purr_page_new_unzeroed(size);
    p->refs = count;
    return p;
}

// Lets go of the page of `count` freed places: at once where a snapshot has it too, which keeps it; else when
// the heap is settled, as another thread may still hold it from the table (one that only reads it, as
// cached_codegen.inc's keys do), unless a place taken first has it again.
static void drop(purr_heap *h, purr_page *p, const uint32_t count)
{
    if (purr_page_refs(p) != count) {
        purr_page_release(p, count);
        return;
    }
    if (h->dropped_count == h->dropped_room) {
        const uint32_t room = h->dropped_room ? h->dropped_room * 2u : 8u;
        h->dropped = purr_realloc(h->dropped, h->dropped_room * sizeof *h->dropped, room * sizeof *h->dropped);
        h->dropped_room = room;
    }
    h->dropped[h->dropped_count++] = p;
}

// The lowest run of `count` free places, taken, or as many new ones at the end.
static uint32_t take_places(purr_heap *h, const uint32_t count)
{
    uint32_t at = 0;
    if (count == 1u) {
        at = h->low[ROW_FREE];
    } else {
        for (uint32_t p = h->low[ROW_FREE]; p && !at;) {
            uint32_t k = 1; // The last place is never free, so a run of them ends before it
            while (k < count && p + k < h->pages && h->place[p + k].kind == PURR_PLACE_FREE) k++;
            if (k == count) at = p;
            else p = marked_from(h, ROW_FREE, p + k);
        }
    }
    if (at) {
        for (uint32_t k = 0; k < count; k++) unmark(h, ROW_FREE, at + k);
        return at;
    }
    at = h->pages ? h->pages : 1u; // Place 0 is no block's
    if ((uint64_t)at + count > UINT32_MAX) purr_out_of_memory();
    // Other runs' threads give this heap's pages copies of their own meanwhile (write_shared_in_runs)
    const bool shared = in_runs;
    if (shared) lock(h);
    make_room(h, at + count);
    if (shared) unlock(h);
    set_pages(h, at + count);
    return at;
}

// The size of the blocks of the page at a place of kind `kind`, as a page's `grain` says it (purr_heap_wrote): 0
// for a block's own page, which is one block
static uint32_t grain_of(const uint8_t kind)
{
    return is_class(kind) ? kind + 3u : 0u;
}

// A page at `count` places from `at`, taken for it, which is of kind `kind`.
static purr_page *place_page(purr_heap *h, const uint32_t at, const uint32_t count, const uint8_t kind, const bool zero)
{
    purr_page *p = new_page(h, count, zero);
    p->first = at;
    p->grain = grain_of(kind);
    const bool shared = in_runs;
    if (shared) lock(h);
    put_pages(h, at, count, p);
    if (shared) unlock(h);
    return p;
}

// `count` places from `at` are free again, their page let go of, and those at the end no longer the heap's.
static void free_places(purr_heap *h, const uint32_t at, const uint32_t count)
{
    purr_page *p = h->page[at];
    const purr_heap_place pl = h->place[at];
    if (is_class(pl.kind)) unmark(h, pl.kind, at); // Its one block left: it had blocks to spare
    const bool shared = in_runs;
    if (shared) lock(h);
    put_pages(h, at, count, NULL);
    if (shared) unlock(h);
    for (uint32_t k = 0; k < count; k++) {
        h->place[at + k] = (purr_heap_place){0};
        mark(h, ROW_FREE, at + k);
    }
    drop(h, p, count);
    while (h->pages > 1u && h->place[h->pages - 1u].kind == PURR_PLACE_FREE) {
        unmark(h, ROW_FREE, h->pages - 1u);
        set_pages(h, h->pages - 1u);
    }
    if (h->pages == 1u) set_pages(h, 0u); // Nothing left: as an empty heap
}

// The block at `block` is free: zeroed, among its page's free blocks, or its page's places free with it where it
// was the last. Anything that isn't where a block of the heap starts is left as it is.
static void free_block(purr_heap *h, const uint64_t block)
{
    if (!block_starts(h, block)) return;
    const uint32_t at = (uint32_t)(block >> PURR_HEAP_PAGE_SHIFT);
    purr_heap_place *pl = &h->place[at];
    if (pl->kind == PURR_PLACE_BLOCK) {
        h->taken -= (uint64_t)PAGE << pl->shift;
        free_places(h, at, 1u << pl->shift);
        return;
    }
    const uint32_t c = pl->kind - 1u;
    h->taken -= (uint64_t)16u << c;
    if (pl->out == 1u) {
        free_places(h, at, 1u);
        return;
    }
    purr_block *b = purr_heap_write(h, block);
    memset(b, 0, (size_t)16u << c); // Freed memory is zero, so it hashes the same everywhere
    if (pl->out-- == per_page(c)) mark(h, pl->kind, at);
    const uint32_t index = (uint32_t)(block & (PAGE - 1u)) >> (c + 4u);
    if (index + 1u != pl->made) {
        b->link = purr_block_link(c | FREE_MARK, pl->free);
        pl->free = (uint16_t)(index + 1u);
        return;
    }
    // The last it made: the page is in use only as far as the block before, and so on down the free blocks that
    // were freed last, while each is the last again
    pl->made--;
    while (pl->free && pl->free == pl->made) {
        purr_block *top = purr_heap_write(h, (uint64_t)at << PURR_HEAP_PAGE_SHIFT | (uint64_t)(pl->made - 1u) << (c + 4u));
        pl->free = (uint16_t)purr_block_next(top);
        top->link = 0;
        pl->made--;
    }
}

void purr_heap_settle(purr_heap *h)
{
    purr_asset_settle(h);
    for (uint32_t i = 0; i < h->dropped_count; i++) purr_page_release(h->dropped[i], purr_page_refs(h->dropped[i]));
    h->dropped_count = 0;
    if (!h->page) return;
    void *old = h->page[-1];
    while (old) {
        purr_page **base = old;
        old = base[0];
        free(base);
    }
    h->page[-1] = NULL;
}

purr_block *purr_heap_write_shared(purr_heap *h, const uint64_t block)
{
    check_allowed(h);
    if (in_runs) return write_shared_in_runs(h, block);
    purr_page *p = h->page[block >> PURR_HEAP_PAGE_SHIFT];
    purr_page *own = purr_page_refs(p) != places(p) ? purr_page_own_copy(p, places(p), in_use(h, p)) : p;
    purr_heap_wrote(own, block);
    if (own != p) { // Code reading the old page meanwhile reads the same bytes
        moved(h); // Before the copy is in the table (moved)
        for (uint32_t k = 0; k < places(own); k++) __atomic_store_n(&h->page[own->first + k], own, __ATOMIC_RELEASE);
    }
    return purr_heap_block(h, block);
}

purr_block *purr_heap_write_over(purr_heap *h, const uint64_t block, const uint32_t bytes)
{
    check_allowed(h);
    if (in_runs) return purr_heap_write(h, block); // Copied whole: the page it replaces is kept (write_shared_in_runs)
    purr_page *p = h->page[block >> PURR_HEAP_PAGE_SHIFT];
    if (purr_page_refs(p) == places(p)) return purr_heap_write(h, block);
    const uint32_t from = (uint32_t)(block - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)) + (uint32_t)sizeof(purr_block);
    purr_page *own = purr_page_own_copy_around(p, places(p), in_use(h, p), from, bytes);
    purr_heap_wrote(own, block);
    moved(h); // Before the copy is in the table (moved)
    for (uint32_t k = 0; k < places(own); k++) __atomic_store_n(&h->page[own->first + k], own, __ATOMIC_RELEASE);
    return purr_heap_block(h, block);
}

void purr_heap_reserve_pages(purr_heap *h, const uint32_t extra_pages)
{
    if (!h || !extra_pages) return;
    check_allowed(h);
    const uint32_t base = h->pages ? h->pages : 1u;
    if ((uint64_t)base + extra_pages > UINT32_MAX) purr_out_of_memory();
    const bool shared = in_runs;
    if (shared) lock(h);
    make_room(h, base + extra_pages);
    if (shared) unlock(h);
}

static uint64_t alloc_block(purr_heap *h, const uint32_t bytes, const uint32_t filled)
{
    check_allowed(h);
#ifdef PURR_HEAP_CHECKS
    if (in_runs && h->run != run_now()) {
        fprintf(stderr, "purr: code on run %u took a block from run %u's heap instead of its own "
                        "(PURR_HEAP_CHECKS)\n", run_now(), h->run);
        abort();
    }
#endif
    const uint64_t size = (uint64_t)sizeof(purr_block) + bytes;
    uint32_t c = 0;
    while (c + 1 < PURR_HEAP_CLASSES && ((uint64_t)16 << c) < size) c++;
    const uint64_t block_size = (uint64_t)16 << c;
    if (block_size < size) purr_out_of_memory(); // Bigger than any block
    h->taken += block_size;
    if (h->taken > h->most) h->most = h->taken;
    if (c >= SMALL) { // A page of its own, in the lowest places free
        const uint32_t shift = c - SMALL, count = 1u << shift;
        const uint32_t at = take_places(h, count);
        h->place[at] = (purr_heap_place){PURR_PLACE_BLOCK, (uint8_t)shift, 0, 0, 0};
        for (uint32_t k = 1; k < count; k++) h->place[at + k] = (purr_heap_place){PURR_PLACE_MORE, (uint8_t)shift, 0, 0, 0};
        purr_page *p = place_page(h, at, count, PURR_PLACE_BLOCK, !filled);
        purr_block *b = (purr_block *)purr_page_data(p);
        if (filled) {
            b->a = b->b = 0;
            // Only the prefix immediately overwritten by the caller may skip clearing.
            memset((uint8_t *)(b + 1) + filled, 0, (size_t)block_size - sizeof *b - filled);
        }
        b->link = purr_block_link(c, 0);
        return (uint64_t)at << PURR_HEAP_PAGE_SHIFT;
    }
    // The lowest page of its class with one to spare, else a page in the lowest place free
    const uint32_t kind = 1u + c;
    uint32_t at = h->low[kind];
    if (!at) {
        at = take_places(h, 1u);
        h->place[at] = (purr_heap_place){(uint8_t)kind, 0, 0, 0, 0};
        place_page(h, at, 1u, (uint8_t)kind, true);
        mark(h, kind, at);
    }
    purr_heap_place *pl = &h->place[at];
    const uint32_t shift = c + 4u;
    uint64_t block = (uint64_t)at << PURR_HEAP_PAGE_SHIFT;
    purr_block *b;
    if (pl->free) { // The last of its blocks freed
        block |= (uint64_t)(pl->free - 1u) << shift;
        b = purr_heap_write(h, block);
        const uint64_t next = purr_block_next(b); // Never past what it's made, in any heap that holds together
        pl->free = next <= pl->made ? (uint16_t)next : 0u;
    } else { // The next it hasn't made
        block |= (uint64_t)pl->made++ << shift;
        b = purr_heap_write(h, block);
    }
    b->link = purr_block_link(c, 0);
    if (++pl->out == per_page(c)) unmark(h, kind, at);
    return block;
}

uint64_t purr_heap_alloc(purr_heap *h, const uint32_t bytes)
{
    return alloc_block(h, bytes, 0);
}

uint64_t purr_heap_alloc_unzeroed(purr_heap *h, const uint32_t bytes, const uint32_t filled)
{
    return alloc_block(h, bytes, filled <= bytes ? filled : 0);
}

void purr_heap_release(purr_heap *h, const uint64_t block)
{
    if (!block) return;
    check_allowed(h);
    if (purr_heap_away(h)) {
        // Another run's block: that heap's places, pages and lists are its own run's thread's, which may be taking
        // or letting go of the very place meanwhile. So nothing of that heap is read or written here: the block is
        // kept by this run's heap as its run and offset, and checked and freed at the join (purr_heap_runs_join).
        // One past any heap's places is no block of one, as purr_heap_has would say
        if (block >> AWAY_RUN_SHIFT) return;
        purr_heap *mine = run_of(h, run_now());
        if (mine->held_count == mine->held_room) {
            const uint32_t room = mine->held_room ? mine->held_room * 2u : 16u;
            mine->held = purr_realloc(mine->held, mine->held_room * sizeof *mine->held, room * sizeof *mine->held);
            mine->held_room = room;
        }
        mine->held[mine->held_count++] = (uint64_t)h->run << AWAY_RUN_SHIFT | block;
        mine->away++;
        __atomic_add_fetch(&h->moves, 1u, __ATOMIC_RELAXED);
        return;
    }
    // Not a block of this heap's, or one freed already (a handle that came as bytes): nothing to do
    if (!purr_heap_has(h, block, sizeof(purr_block)) || purr_block_class(purr_heap_block(h, block)) >= PURR_HEAP_CLASSES) return;
    purr_asset_origin_clear(h, block);
    purr_block *b = purr_heap_write(h, block);
    b->link = purr_block_link(purr_block_class(b), h->pending);
    h->pending = block;
    if (h->base && !in_runs) h->base->runs_pending |= 1u << h->run; // For the owner's flush to find
    __atomic_add_fetch(&h->moves, 1u, __ATOMIC_RELAXED);
}

void purr_heap_flush_pending(purr_heap *h)
{
    check_allowed(h);
    while (h->pending) {
        const uint64_t block = h->pending;
        if (!block_starts(h, block)) { // Only a list that came as bytes and went round: the rest isn't the heap's
            h->pending = 0;
            break;
        }
        h->pending = purr_block_next(purr_heap_block(h, block));
        free_block(h, block);
    }
    // Other runs' blocks the row let go of: in the order the join frees them, which walks `held` from its end. That
    // is the order they had when they were linked through their own headers, the row done last first and each
    // row's in the order let go of, so each block a later allocation gets is the one it got then
    if (h->away) {
        uint64_t *row = h->held + h->held_count - h->away;
        for (uint64_t i = 0, j = h->away - 1u; i < j; i++, j--) {
            const uint64_t ref = row[i];
            row[i] = row[j];
            row[j] = ref;
        }
        h->away = 0;
    }
    // Outside runs, an owner's flush is all of its runs' heaps'
    if (h->runs_pending && !in_runs) {
        const uint32_t which = h->runs_pending;
        h->runs_pending = 0u;
        for (uint32_t run = 1; run < PURR_HEAP_RUNS; run++) {
            if (which >> run & 1u) purr_heap_flush_pending(run_of(h, run));
        }
    }
}

void purr_heap_drop_later(purr_heap *h, const uint8_t id[32], const uint64_t block)
{
    purr_heap *mine = run_of(h, run_now());
    if (mine->later_count == mine->later_room) {
        const uint32_t room = mine->later_room ? mine->later_room * 2u : 8u;
        mine->later = purr_realloc(mine->later, mine->later_room * sizeof *mine->later, room * sizeof *mine->later);
        mine->later_room = room;
    }
    purr_heap_later *item = &mine->later[mine->later_count++];
    item->home = h;
    item->block = block;
    memcpy(item->id, id, sizeof item->id);
}

void purr_heap_runs_join(purr_heap *base)
{
    // A row always flushes; a run that ended otherwise, first, so that no block a run's own row let go of is still
    // waiting to be freed when another run's kept handle to it is checked below
    for (uint32_t run = 0; run < PURR_HEAP_RUNS; run++) {
        purr_heap *h = run_made(base, run);
        if (!h) break;
        if (h->pending | h->away) purr_heap_flush_pending(h);
    }
    // In the runs' order, which is the same whichever threads had them
    for (uint32_t run = 0; run < PURR_HEAP_RUNS; run++) {
        purr_heap *h = run_made(base, run);
        if (!h) break;
        for (uint32_t i = 0; i < h->later_count; i++) purr_asset_drop(h->later[i].home, h->later[i].id, h->later[i].block);
        h->later_count = 0u;
        // Other runs' blocks it let go of, checked here, where no heap's places move: a handle that came as bytes
        // can name a place that has no block, or a block that its own run let go of, or took again, in the round.
        // Each gets the answer one thread gives it, the same whichever threads had the runs
        for (uint32_t i = h->held_count; i-- > 0;) {
            purr_heap *home = run_of(base, (uint32_t)(h->held[i] >> AWAY_RUN_SHIFT));
            const uint64_t block = h->held[i] & ((UINT64_C(1) << AWAY_RUN_SHIFT) - 1u);
            if (!purr_heap_has(home, block, sizeof(purr_block)) || purr_block_class(purr_heap_block(home, block)) >= PURR_HEAP_CLASSES) continue;
            purr_asset_origin_clear(home, block);
            free_block(home, block);
        }
        h->held_count = 0u;
    }
    for (uint32_t run = 0; run < PURR_HEAP_RUNS; run++) {
        purr_heap *h = run_made(base, run);
        if (!h) break;
        for (uint32_t i = 0; i < h->retired_count; i++) purr_page_release(h->retired[i], places(h->retired[i]));
        h->retired_count = 0u;
    }
}

void purr_heap_copy(purr_heap *to, const purr_heap *from)
{
    if (to == from) return;
    purr_heap_use(to);
    if (to->origins != from->origins) {
        purr_asset_origins_retain(from->origins);
        purr_asset_origins_release(to->origins);
        to->origins = from->origins;
    }
    if (to->assets != from->assets) {
        purr_asset_pool_retain(from->assets);
        purr_asset_pool_release(to->assets);
        to->assets = from->assets;
    }
    // Skip refcount traffic for identical page pointers (safe because `from` holds its own refs).
    const uint32_t had = to->pages, has = from->pages;
    const uint32_t shared = has < had ? has : had;
    purr_page *drop[64];
    uint32_t dropped = 0;
    for (uint32_t i = 0; i < shared; i++) {
        purr_page *const src = from->page[i], *const dst = to->page[i];
        if (dst == src) continue;
        if (src) purr_page_retain(src);
        if (dst) {
            if (dropped == 64u) {
                purr_page_release_many(drop, dropped);
                dropped = 0;
            }
            drop[dropped++] = dst;
        }
    }
    if (dropped) purr_page_release_many(drop, dropped);
    for (uint32_t i = shared; i < has; i++) {
        if (from->page[i]) purr_page_retain(from->page[i]);
    }
    if (had > shared) purr_page_release_many(to->page + shared, had - shared);
    make_room(to, has);
    purr_heap_settle(to); // Snapshots are taken while nothing else runs on it
    if (has) {
        memcpy(to->page, from->page, has * sizeof *to->page);
        memcpy(to->place, from->place, has * sizeof *to->place);
        memcpy(to->index, from->index, (size_t)groups(has) * ROWS * sizeof *to->index);
    }
    if (had > has) { // Past its places, as a heap's are: nothing
        memset(to->page + has, 0, (had - has) * sizeof *to->page);
        memset(to->place + has, 0, (had - has) * sizeof *to->place);
        memset(to->index + (size_t)groups(has) * ROWS, 0, (size_t)(groups(had) - groups(has)) * ROWS * sizeof *to->index);
    }
    memcpy(to->low, from->low, sizeof to->low);
    to->pages = has;
    to->taken = from->taken;
    to->most = from->most;
    to->pending = from->pending;
}

uint64_t purr_heap_hash(uint64_t h, const purr_heap *heap)
{
    h = purr_hash_more(h, &heap->pages, sizeof heap->pages);
    if (heap->pages) h = purr_hash_more(h, heap->place, heap->pages * sizeof *heap->place);
    h = purr_hash_more(h, &heap->pending, sizeof heap->pending);
    for (uint32_t i = 1; i < heap->pages; i += span(heap, i)) {
        purr_page *p = heap->page[i];
        if (!p) continue;
        const uint64_t page = purr_page_hash(p, in_use(heap, p));
        h = purr_hash_more(h, &page, sizeof page);
    }
    // Authenticate the descriptor registry too: omitting a lease from received
    // metadata must not pass merely because the descriptor's page is unchanged.
    // This commutative sum is independent of outside-state hash-table ordering.
    if (heap->assets && heap->assets->count) {
        h = purr_hash_more(h, &heap->assets->leases, sizeof heap->assets->leases);
        h = purr_hash_more(h, &heap->assets->descriptors, sizeof heap->assets->descriptors);
    }
    return h;
}

void purr_heap_stale(const purr_heap *heap, purr_stale_pages *s)
{
    for (uint32_t i = 1; i < heap->pages; i += span(heap, i)) {
        if (heap->page[i]) purr_page_stale(s, heap->page[i], in_use(heap, heap->page[i]));
    }
}

uint64_t purr_heap_block_hash(purr_heap *h, const uint64_t block)
{
    purr_page *p = h->page[block >> PURR_HEAP_PAGE_SHIFT];
    const uint64_t hash = purr_page_hash(p, in_use(h, p));
    __atomic_add_fetch(&h->moves, 1u, __ATOMIC_RELAXED);
    return hash;
}

void purr_heap_free(purr_heap *h)
{
    purr_asset_origins_release(h->origins);
    purr_asset_pool_release(h->assets);
    if (h->pages) purr_page_release_many(h->page, h->pages);
    purr_heap_settle(h);
    free(h->dropped);
    free(h->place);
    free(h->index);
    if (h->page) free(h->page - 1);
    for (uint32_t i = 0; i < h->retired_count; i++) purr_page_release(h->retired[i], places(h->retired[i]));
    free(h->retired);
    free(h->later);
    free(h->held);
    // Its runs' heaps with it; a run's heap is still its owner's
    for (uint32_t i = 0; h->runs && i < PURR_HEAP_RUNS - 1u; i++) purr_heap_free(&h->runs[i]);
    free(h->runs);
    purr_heap *base = h->base;
    const uint32_t run = h->run;
    uint8_t *const used = h->used;
    memset(h, 0, sizeof *h);
    h->base = base;
    h->run = run;
    h->used = used;
    if (used) *used = 0u;
}

// Packed: its blocks waiting to be freed and its places, what's at each, and
// each page's bytes in use: a class's page as its free blocks' numbers, last
// freed first, and the bytes of the rest, so a free block takes two bytes.
// A free place is its 8 bytes there, and nothing else.

static uint32_t packed_page_size(const purr_heap *h, const uint32_t at)
{
    const purr_heap_place pl = h->place[at];
    if (!is_class(pl.kind)) return used_at(h, at);
    return (uint32_t)(pl.made - pl.out) * 2u + ((uint32_t)pl.out << (pl.kind + 3u));
}

uint32_t purr_heap_packed_size(const purr_heap *h)
{
    uint64_t size = (uint64_t)purr_asset_packed_size(h) + sizeof h->pending + sizeof h->pages
        + (uint64_t)h->pages * sizeof *h->place;
    for (uint32_t i = 1; i < h->pages; i += span(h, i)) {
        if (h->page[i]) size += packed_page_size(h, i);
    }
    if (size > UINT32_MAX) purr_out_of_memory();
    return (uint32_t)size;
}

// A class's page's blocks, a bit each, in words of 64.
#define PAGE_WORDS (PAGE / 16u / 64u)

static bool is_set(const uint64_t *bits, const uint32_t i)
{
    return bits[i >> 6] >> (i & 63u) & 1u;
}

static void pack_page(const purr_heap *h, const uint32_t at, purr_writer *w)
{
    const purr_heap_place pl = h->place[at];
    const uint8_t *data = purr_page_data(h->page[at]);
    if (!is_class(pl.kind)) {
        purr_write_bytes(w, data, used_at(h, at));
        return;
    }
    const uint32_t shift = pl.kind + 3u;
    uint64_t freed[PAGE_WORDS] = {0};
    uint32_t next = pl.free;
    for (uint32_t left = pl.made - pl.out; left && next; left--) {
        purr_write_u16(w, (uint16_t)next);
        freed[(next - 1u) >> 6] |= UINT64_C(1) << ((next - 1u) & 63u);
        next = free_after(h->page[at], next - 1u, shift, pl.made);
    }
    // The blocks handed out, in runs of them
    for (uint32_t i = 0; i < pl.made;) {
        if (is_set(freed, i)) {
            i++;
            continue;
        }
        uint32_t end = i + 1u;
        while (end < pl.made && !is_set(freed, end)) end++;
        purr_write_bytes(w, data + ((size_t)i << shift), (end - i) << shift);
        i = end;
    }
}

void purr_heap_pack(const purr_heap *h, purr_writer *w)
{
    purr_asset_pack_heap(h, w, false, NULL);
    purr_write_u64(w, h->pending);
    purr_write_u32(w, h->pages);
    if (h->pages) purr_write_bytes(w, h->place, h->pages * sizeof *h->place);
    for (uint32_t i = 1; i < h->pages; i += span(h, i)) {
        if (h->page[i]) pack_page(h, i, w);
    }
}

// The page at a place `pl` of a heap being read, from what pack_page wrote: false where it isn't one. Its free
// blocks' numbers say each once, the first the place's, below what it's made; each is zeros and its link again.
static bool unpack_page(const purr_heap_place pl, purr_page *p, purr_reader *r)
{
    uint8_t *data = purr_page_data(p);
    if (!is_class(pl.kind)) {
        const uint8_t *bytes = purr_read_bytes(r, p->size);
        if (bytes) memcpy(data, bytes, p->size);
        return bytes != NULL;
    }
    const uint32_t c = pl.kind - 1u, shift = c + 4u, count = pl.made - pl.out;
    uint64_t freed[PAGE_WORDS] = {0};
    uint32_t last = 0;
    for (uint32_t k = 0; k < count; k++) {
        const uint32_t next = purr_read_u16(r);
        if (r->failed || !next || next > pl.made || (k == 0 && next != pl.free) || is_set(freed, next - 1u)) return false;
        freed[(next - 1u) >> 6] |= UINT64_C(1) << ((next - 1u) & 63u);
        if (last) ((purr_block *)(void *)(data + ((size_t)(last - 1u) << shift)))->link = purr_block_link(c | FREE_MARK, next);
        last = next;
    }
    if (last) ((purr_block *)(void *)(data + ((size_t)(last - 1u) << shift)))->link = purr_block_link(c | FREE_MARK, 0);
    for (uint32_t i = 0; i < pl.made;) {
        if (is_set(freed, i)) {
            i++;
            continue;
        }
        uint32_t end = i + 1u;
        while (end < pl.made && !is_set(freed, end)) end++;
        const uint8_t *bytes = purr_read_bytes(r, (end - i) << shift);
        if (!bytes) return false;
        memcpy(data + ((size_t)i << shift), bytes, (size_t)(end - i) << shift);
        i = end;
    }
    return true;
}

// `pages` places of an empty heap, what's at them read already: false, and
// nothing kept of them, where they aren't a heap's.
static bool take_places_read(purr_heap *h, const uint32_t pages, const uint64_t pending)
{
    uint64_t taken = 0;
    if (!places_hold(h->place, pages, &taken)) {
        if (pages) memset(h->place, 0, pages * sizeof *h->place);
        return false;
    }
    h->pages = pages;
    h->pending = pending;
    h->taken = taken;
    h->most = taken;
    return true;
}

bool purr_heap_unpack(purr_heap *h, purr_reader *r)
{
    if (!purr_asset_unpack_heap(h, r, NULL)) { r->failed = true; return false; }
    const uint64_t pending = purr_read_u64(r);
    const uint32_t pages = purr_read_u32(r);
    if (r->failed || (uint64_t)pages * sizeof *h->place > r->size - r->at) {
        r->failed = true;
        return false;
    }
    if (pages) {
        make_room(h, pages);
        memcpy(h->place, purr_read_bytes(r, pages * (uint32_t)sizeof *h->place), pages * sizeof *h->place);
    }
    if (!take_places_read(h, pages, pending)) r->failed = true;
    for (uint32_t i = 1; !r->failed && i < h->pages; i += span(h, i)) {
        if (h->place[i].kind == PURR_PLACE_FREE) continue;
        const uint32_t count = span(h, i);
        // What it says of its page is there to read, at the least (a free block is two bytes of it)
        const uint64_t least = packed_page_size(h, i);
        if (r->size - r->at < least) {
            r->failed = true;
            break;
        }
        purr_page *p = purr_page_new(count << PURR_HEAP_PAGE_SHIFT);
        p->first = i;
        p->grain = grain_of(h->place[i].kind);
        p->refs = count;
        put_pages(h, i, count, p);
        if (!unpack_page(h->place[i], p, r)) r->failed = true;
    }
    if (!r->failed && !chains_hold(h)) r->failed = true;
    if (!r->failed) index_places(h);
    purr_heap_settle(h);
    if (!r->failed && !purr_asset_validate_heap(h)) r->failed = true;
    return !r->failed;
}

// Packed as part of a delta: its places and blocks waiting to be freed as
// numbers, what's at each place as a region, then its pages as regions.

void purr_heap_pack_delta(const purr_heap *h, const purr_heap *base, purr_delta_writer *d)
{
    purr_asset_pack_heap(h, &d->bytes, d->assets, d->xor ? base : NULL);
    purr_delta_number(d, h->pages);
    purr_delta_number64(d, h->pending);
    const uint32_t had = base ? base->pages : 0u;
    if (h->pages) {
        purr_delta_region(d, h->place, h->pages * (uint32_t)sizeof *h->place, had ? base->place : NULL,
                          had * (uint32_t)sizeof *h->place, false, sizeof *h->place);
    }
    for (uint32_t i = 1; i < h->pages; i += span(h, i)) {
        const purr_page *p = h->page[i];
        if (!p) continue;
        const purr_page *b = page_at(base, i);
        purr_delta_asset_region(d, purr_page_data(p), in_use(h, p), b ? purr_page_data(b) : NULL, b ? in_use(base, b) : 0u,
                                b == p, purr_asset_origin_page(h, i));
    }
    purr_delta_close(d);
}

bool purr_heap_unpack_delta(purr_heap *h, const purr_heap *base, purr_delta_reader *d)
{
    if (!purr_asset_unpack_heap(h, &d->bytes, d->xor ? base : NULL)) return false;
    const uint32_t pages = purr_delta_get_number(d);
    const uint64_t pending = purr_delta_get_number64(d);
    if (d->bytes.failed) return false;
    // What's at its places is a region, which can be all zeros in a few bytes: past the base's, a byte of the
    // delta for every 1,024 places at least, so that bytes saying any number can't take more memory than that
    const uint32_t had = base ? base->pages : 0u;
    if (pages > had && (uint64_t)(pages - had) > ((uint64_t)(d->bytes.size - d->bytes.at) + 1u) * 1024u) return false;
    // A place, its page and its group's part of the index, with room for twice as many at most
    if (!purr_budget_take((uint64_t)pages * 2u * (sizeof *h->place + sizeof *h->page + sizeof *h->index))) return false;
    if (pages) {
        make_room(h, pages);
        if (!purr_delta_get(d, h->place, pages * (uint32_t)sizeof *h->place, had ? base->place : NULL,
                            had * (uint32_t)sizeof *h->place)) {
            memset(h->place, 0, pages * sizeof *h->place);
            return false;
        }
    }
    if (!take_places_read(h, pages, pending)) return false;
    for (uint32_t i = 1; i < h->pages; i += span(h, i)) {
        if (h->place[i].kind == PURR_PLACE_FREE) continue;
        const uint32_t count = span(h, i), size = count << PURR_HEAP_PAGE_SHIFT;
        purr_page *b = page_at(base, i); // Shared where it's the same
        const purr_asset_origin *previous = base ? purr_asset_origin_page(base, i) : NULL;
        purr_asset_origin origin = previous ? *previous : (purr_asset_origin){0};
        purr_page *p = purr_delta_asset_page(d, used_at(h, i), size, count, b, b ? in_use(base, b) : 0u,
                                             b && b->size == size, &origin);
        if (!p) {
            purr_heap_settle(h);
            return false;
        }
        if (origin.data) purr_asset_origin_set(h, i, origin);
        if (p != b) {
            p->first = i;
            p->grain = grain_of(h->place[i].kind);
        } else if (p->grain && p->grain < grain_of(h->place[i].kind)) {
            // The base's page, whose blocks were smaller there than they are here (bytes from elsewhere can say
            // so): a write here would say too few lines of it, so it's this heap's own copy
            if (!purr_budget_take(sizeof *b + (uint64_t)b->size)) {
                purr_page_release(b, count);
                purr_heap_settle(h);
                return false;
            }
            p = purr_page_copy(b, count, b->size);
            p->grain = grain_of(h->place[i].kind);
            purr_page_release(b, count); // (The references it was shared with: the base keeps its own)
        }
        put_pages(h, i, count, p);
    }
    const bool held = chains_hold(h);
    if (held) index_places(h);
    purr_heap_settle(h);
    return held && purr_delta_closed(d) && purr_asset_validate_heap(h);
}

// Its regions' hashes, as a delta has them: what's at its places, then each
// page with how far its place is past the one before.

void purr_heap_hash_pages(const purr_heap *h, purr_writer *w)
{
    uint32_t count = 0;
    for (uint32_t i = 1; i < h->pages; i += span(h, i)) count += h->page[i] != NULL;
    purr_write_varint(w, h->pages ? count + 1u : 0u);
    if (!h->pages) return;
    purr_write_u64(w, purr_hash(h->place, h->pages * sizeof *h->place));
    uint32_t at = 0;
    for (uint32_t i = 1; i < h->pages; i += span(h, i)) {
        purr_page *p = h->page[i];
        if (!p) continue;
        purr_write_varint(w, i - at);
        purr_write_u64(w, purr_page_hash(p, in_use(h, p)));
        at = i;
    }
}

void purr_heap_need_pages(const purr_heap *base, purr_needs *n)
{
    const uint32_t count = purr_needs_count(n);
    if (!count) return;
    const bool any = base && base->pages;
    purr_needs_put(n, any, any ? purr_hash(base->place, base->pages * sizeof *base->place) : 0u);
    uint64_t at = 0; // The place their page starts at
    for (uint32_t i = 1; i < count; i++) {
        const uint32_t gap = purr_read_varint(&n->list);
        if (!gap) n->list.failed = true;
        at += gap;
        purr_page *b = !n->list.failed && at < UINT32_MAX ? page_at(base, (uint32_t)at) : NULL;
        purr_needs_put(n, b != NULL, b ? purr_page_hash(b, in_use(base, b)) : 0u);
    }
}
// ---------------------------------------------------------------------------
// An owner's heaps, one for each run (purr/heap.h, A heap in runs), as the
// functions for a world's heaps go through them: a world's heaps are numbered
// slot by slot, a slot's runs in a row.

static bool blank(const purr_heap *h);

// It never held anything since it was made or freed, as most runs' heaps of a world: nothing to let go of.
static bool empty(const purr_heap *h)
{
    return !(h->pages | h->dropped_count | h->retired_count | h->later_count | h->held_count) && !h->page && !h->most && !h->pending
        && !h->assets && !h->assets_retired && !h->origins;
}

// `to`'s runs' heaps become `from`'s (NULL: none), sharing their pages.
static void copy_runs(purr_heap *to, const purr_heap *from)
{
    for (uint32_t run = 1; run < PURR_HEAP_RUNS; run++) {
        const purr_heap *theirs = run_made(from, run);
        purr_heap *ours = run_made(to, run);
        if (blank(theirs) && (!ours || empty(ours))) continue;
        if (!ours) ours = run_of(to, run);
        if (blank(theirs)) purr_heap_free(ours);
        else purr_heap_copy(ours, theirs);
    }
    to->runs_pending = from ? from->runs_pending : 0u;
}

// After its runs' heaps were read from bytes: which of them have blocks waiting to be freed.
static void mark_pending(purr_heap *base)
{
    base->runs_pending = 0u;
    for (uint32_t run = 1; run < PURR_HEAP_RUNS; run++) {
        const purr_heap *h = run_made(base, run);
        if (h && h->pending) base->runs_pending |= 1u << run;
    }
}

// ---------------------------------------------------------------------------
// A world's heaps

static const uint16_t no_slots[PURR_HEAP_IDS]; // Every id is the first heap
static const uint16_t no_ids[1];
const uint16_t *purr_heap_slots = no_slots;
const uint16_t *purr_heap_ids = no_ids;
uint32_t purr_heap_count = 1u;

void purr_heaps_shape(const uint16_t *slots, const uint16_t *ids, const uint32_t count)
{
    purr_heap_slots = slots ? slots : no_slots;
    purr_heap_ids = slots ? ids : no_ids;
    purr_heap_count = slots ? count : 1u;
}

purr_heap *purr_heaps_make(purr_heaps *hs)
{
    purr_heap *all = __atomic_load_n(&hs->all, __ATOMIC_ACQUIRE);
    if (all) return all;
    // (After them, a byte for each: whether it was ever used. Most owners never have text or lists, and looking at each
    // heap to see that was a third of what a copy of a world's heaps cost)
    const size_t count = purr_heap_count, used = (count + 7u) / 8u;
    purr_heap *made = purr_alloc_zeroed(1u, count * sizeof *made + used * sizeof(uint64_t));
    for (size_t i = 0; i < count; i++) made[i].used = (uint8_t *)(made + count) + i;
    if (__atomic_compare_exchange_n(&hs->all, &all, made, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return made;
    free(made); // Another thread's are the world's
    return all;
}

static const purr_heap nothing; // An empty heap, to pack and hash in the place of one that isn't made

// The heap in `slot`, or NULL when the world's heaps aren't made: all empty.
static purr_heap *slot_heap(const purr_heaps *hs, const uint32_t slot)
{
    purr_heap *all = hs ? __atomic_load_n(&hs->all, __ATOMIC_ACQUIRE) : NULL;
    return all ? all + slot : NULL;
}

// The first slot from `slot` on whose heap was ever used in either of two worlds' heaps (NULL: none of its own)
static uint32_t next_used(const purr_heap *a, const purr_heap *b, uint32_t slot)
{
    const uint8_t *const ours = a ? a->used : NULL, *const theirs = b ? b->used : NULL;
    while (slot < purr_heap_count) {
        uint64_t x = 0, y = 0; // Eight at once, from where the eight start
        const uint32_t from = slot & ~7u;
        if (ours) memcpy(&x, ours + from, sizeof x);
        if (theirs) memcpy(&y, theirs + from, sizeof y);
        if (!(x | y)) {
            slot = from + 8u;
            continue;
        }
        if ((ours && ours[slot]) || (theirs && theirs[slot])) return slot;
        slot++;
    }
    return purr_heap_count;
}

// ...to read: an empty one for a world whose heaps aren't made.
static const purr_heap *slot_read(const purr_heaps *hs, const uint32_t slot)
{
    const purr_heap *heap = slot_heap(hs, slot);
    return heap ? heap : &nothing;
}

// A world's heaps by number: a slot's first, then its runs', slot by slot. NULL
// for one that isn't made.
#define NUMBERS (purr_heap_count * PURR_HEAP_RUNS)

static purr_heap *numbered(const purr_heaps *hs, const uint32_t number)
{
    return run_made(slot_heap(hs, number / PURR_HEAP_RUNS), number % PURR_HEAP_RUNS);
}

// ...made if it isn't.
static purr_heap *numbered_make(purr_heaps *hs, const uint32_t number)
{
    return run_of(purr_heaps_make(hs) + number / PURR_HEAP_RUNS, number % PURR_HEAP_RUNS);
}

// The number after `number` that either of two worlds' heaps (NULL: none) may have a heap for: the next, or the
// next slot's first where neither has made the runs' heaps of this one. Most owners never have.
static uint32_t after(const purr_heaps *a, const purr_heaps *b, const uint32_t number)
{
    const uint32_t slot = number / PURR_HEAP_RUNS;
    const purr_heap *ours = slot_heap(a, slot), *theirs = slot_heap(b, slot);
    const bool runs = (ours && __atomic_load_n(&ours->runs, __ATOMIC_ACQUIRE)) || (theirs && __atomic_load_n(&theirs->runs, __ATOMIC_ACQUIRE));
    return runs ? number + 1u : (slot + 1u) * PURR_HEAP_RUNS;
}

// What a packed world and a hash call it: its id, and its run above that.
static uint32_t number_name(const uint32_t number)
{
    return purr_heap_ids[number / PURR_HEAP_RUNS] | number % PURR_HEAP_RUNS << PURR_HEAP_ID_BITS;
}

// It holds nothing: it's as a heap that isn't there.
static bool blank(const purr_heap *h)
{
    return !h || h->pages == 0;
}

// Whether a heap is its base's as it stands: what's at each place, and every
// page the same page.
static bool same_heap(const purr_heap *h, const purr_heap *base)
{
    if (blank(h) || blank(base)) return blank(h) && blank(base);
    if (h->pending != base->pending || h->pages != base->pages || h->assets != base->assets
        || memcmp(h->place, base->place, h->pages * sizeof *h->place) != 0) {
        return false;
    }
    for (uint32_t i = 0; i < h->pages; i++) {
        if (h->page[i] != base->page[i]) return false;
    }
    return true;
}

void purr_heaps_copy_all(purr_heaps *to, const purr_heaps *from)
{
    if (to == from) return;
    const purr_heap *theirs = slot_heap(from, 0);
    purr_heap *ours = slot_heap(to, 0);
    if (!theirs && !ours) return;
    if (!ours) ours = purr_heaps_make(to);
#ifdef PURR_HEAP_CHECKS
    for (uint32_t i = 0; i < purr_heap_count; i++) {
        if ((*ours[i].used || (empty(&ours[i]) && !ours[i].runs)) && (!theirs || *theirs[i].used || (empty(&theirs[i]) && !theirs[i].runs))) continue;
        fprintf(stderr, "purr: the heap with id %d has something, and its world says it was never used (PURR_HEAP_CHECKS)\n", purr_heap_ids[i]);
        abort();
    }
#endif
    for (uint32_t i = next_used(ours, theirs, 0u); i < purr_heap_count; i = next_used(ours, theirs, i + 1u)) {
        if (theirs) {
            if (!theirs[i].pages && !ours[i].pages && !theirs[i].origins && !ours[i].origins
                && !theirs[i].assets && !ours[i].assets && !theirs[i].pending && !ours[i].pending
                && ours[i].most == theirs[i].most && !ours[i].dropped_count && !ours[i].assets_retired
                && (!ours[i].page || !ours[i].page[-1])) {
                // Empty on both sides: nothing to copy
            } else {
                purr_heap_copy(&ours[i], &theirs[i]);
            }
        } else {
            purr_heap_free(&ours[i]);
        }
        if (theirs && (theirs[i].runs || ours[i].runs)) copy_runs(&ours[i], &theirs[i]);
    }
}

void purr_heaps_keep(purr_heaps *to, const purr_heaps *from, const uint32_t id)
{
    if (to == from) return;
    const purr_heap *theirs = slot_heap(from, 0);
    purr_heap *ours = slot_heap(to, 0);
    if (!theirs && !ours) return;
    if (!ours) ours = purr_heaps_make(to);
    const uint32_t i = purr_heap_slots[id & (PURR_HEAP_IDS - 1u)];
    if (theirs) purr_heap_copy(&ours[i], &theirs[i]);
    else purr_heap_free(&ours[i]);
    if (theirs && (theirs[i].runs || ours[i].runs)) copy_runs(&ours[i], &theirs[i]);
}

void purr_heaps_free(purr_heaps *hs)
{
    purr_heap *all = slot_heap(hs, 0);
    for (uint32_t i = 0; all && i < purr_heap_count; i++) purr_heap_free(&all[i]);
    free(all);
    hs->all = NULL;
}

void purr_heaps_flush_all(purr_heaps *hs)
{
    purr_heap *all = slot_heap(hs, 0);
    for (uint32_t i = next_used(all, NULL, 0u); all && i < purr_heap_count; i = next_used(all, NULL, i + 1u)) purr_heap_flush(&all[i]);
}

void purr_heaps_settle_all(purr_heaps *hs)
{
    purr_heap *all = slot_heap(hs, 0);
    for (uint32_t i = next_used(all, NULL, 0u); all && i < purr_heap_count; i = next_used(all, NULL, i + 1u)) {
        purr_heap_settle(&all[i]);
        for (uint32_t run = 1; all[i].runs && run < PURR_HEAP_RUNS; run++) purr_heap_settle(&all[i].runs[run - 1u]);
    }
}

// The first heap as a world of one heap hashes, then each of the others that
// has handed anything out, with its id and run: the same whichever were made.
uint64_t purr_heaps_hash(uint64_t h, const purr_heaps *hs)
{
    h = purr_heap_hash(h, slot_read(hs, 0));
    for (uint32_t number = 1; number < NUMBERS; number = after(hs, NULL, number)) {
        const purr_heap *heap = numbered(hs, number);
        if (blank(heap)) continue;
        const uint32_t name = number_name(number);
        h = purr_hash_more(h, &name, sizeof name);
        h = purr_heap_hash(h, heap);
    }
    return h;
}

void purr_heaps_stale(const purr_heaps *hs, purr_stale_pages *s)
{
    for (uint32_t number = 0; number < NUMBERS; number = after(hs, NULL, number)) {
        const purr_heap *heap = numbered(hs, number);
        if (!blank(heap)) purr_heap_stale(heap, s);
    }
}

// Packed: the first heap, as a world of one heap is, then how many of the
// others have handed anything out, and for each its id (its run above it), its
// packed size and the heap.

uint32_t purr_heaps_packed_size(const purr_heaps *hs)
{
    uint64_t size = (uint64_t)purr_heap_packed_size(slot_read(hs, 0)) + sizeof(uint32_t);
    for (uint32_t number = 1; number < NUMBERS; number = after(hs, NULL, number)) {
        const purr_heap *heap = numbered(hs, number);
        if (!blank(heap)) size += 2u * sizeof(uint32_t) + purr_heap_packed_size(heap);
    }
    if (size > UINT32_MAX) purr_out_of_memory();
    return (uint32_t)size;
}

void purr_heaps_pack(const purr_heaps *hs, purr_writer *w)
{
    purr_heap_pack(slot_read(hs, 0), w);
    uint32_t count = 0;
    for (uint32_t number = 1; number < NUMBERS; number = after(hs, NULL, number)) count += !blank(numbered(hs, number));
    purr_write_u32(w, count);
    for (uint32_t number = 1; number < NUMBERS; number = after(hs, NULL, number)) {
        const purr_heap *heap = numbered(hs, number);
        if (blank(heap)) continue;
        purr_write_u32(w, number_name(number));
        purr_write_u32(w, purr_heap_packed_size(heap));
        purr_heap_pack(heap, w);
    }
}

// The one of `others` with that id, made if it isn't there
static purr_heaps *other_heaps(purr_heaps_other **others, uint32_t *count, const uint32_t id)
{
    for (uint32_t i = 0; i < *count; i++) {
        if ((*others)[i].id == id) return &(*others)[i].heaps;
    }
    *others = purr_realloc(*others, *count * sizeof **others, (*count + 1u) * sizeof **others);
    purr_heaps_other *o = &(*others)[(*count)++];
    *o = (purr_heaps_other){id, {0}};
    return &o->heaps;
}

static bool unpack_heaps(purr_heaps *hs, purr_reader *r, purr_heaps_other **others, uint32_t *others_count)
{
    if (!purr_heap_unpack(purr_heaps_of(hs, 0u), r)) return false;
    const uint32_t count = purr_read_u32(r);
    for (uint32_t i = 0; i < count && !r->failed; i++) {
        const uint32_t name = purr_read_u32(r);
        const uint32_t size = purr_read_u32(r);
        const uint8_t *bytes = purr_read_bytes(r, size);
        const uint32_t id = name & (PURR_HEAP_IDS - 1u);
        if (!bytes || name == 0 || name >= PURR_HEAP_IDS * PURR_HEAP_RUNS) {
            r->failed = true;
            break;
        }
        // An owner this build of the game hasn't (the world is another build's,
        // carried over): no field is left to say where its blocks are. (Or its
        // objects are plain values now, made of those: purr/carry.h asks.)
        const uint32_t slot = purr_heap_slots[id];
        const bool other = id && (!slot || purr_heap_ids[slot] != id);
        if (other && !others) continue;
        purr_heap *heap = other ? purr_heaps_of(other_heaps(others, others_count, id), name - id) : purr_heaps_of(hs, name);
        purr_reader part = {bytes, size, 0, false};
        if (!blank(heap) || !purr_heap_unpack(heap, &part) || part.at != size) r->failed = true;
    }
    purr_heap *all = slot_heap(hs, 0);
    for (uint32_t slot = 0; all && slot < purr_heap_count; slot++) mark_pending(&all[slot]);
    return !r->failed;
}

bool purr_heaps_unpack(purr_heaps *hs, purr_reader *r)
{
    return unpack_heaps(hs, r, NULL, NULL);
}

bool purr_heaps_unpack_others(purr_heaps *hs, purr_reader *r, purr_heaps_other **others, uint32_t *count)
{
    return unpack_heaps(hs, r, others, count);
}

// In a delta: the first heap, then how many of the others aren't their
// base's as it stands, and for each its number and the heap. The rest are the
// base's, shared.

void purr_heaps_pack_delta(const purr_heaps *hs, const purr_heaps *base, purr_delta_writer *d)
{
    purr_heap_pack_delta(slot_read(hs, 0), slot_heap(base, 0), d);
    uint32_t count = 0;
    for (uint32_t number = 1; number < NUMBERS; number = after(hs, base, number)) count += !same_heap(numbered(hs, number), numbered(base, number));
    purr_delta_number(d, count);
    for (uint32_t number = 1; number < NUMBERS; number = after(hs, base, number)) {
        const purr_heap *heap = numbered(hs, number), *from = numbered(base, number);
        if (same_heap(heap, from)) continue;
        purr_delta_number(d, number);
        purr_heap_pack_delta(heap ? heap : &nothing, blank(from) ? NULL : from, d);
    }
}

bool purr_heaps_unpack_delta(purr_heaps *hs, const purr_heaps *base, purr_delta_reader *d)
{
    if (!purr_heap_unpack_delta(purr_heaps_of(hs, 0u), slot_heap(base, 0), d)) return false;
    const uint32_t count = purr_delta_get_number(d);
    if (d->bytes.failed || count >= NUMBERS) return !d->bytes.failed && count == 0;
    uint32_t next = 1; // The first number not yet read or taken from the base
    for (uint32_t i = 0; i <= count; i++) {
        const uint32_t number = i < count ? purr_delta_get_number(d) : NUMBERS;
        if (d->bytes.failed || number < next || number > NUMBERS || (i < count && number == NUMBERS)) return false;
        for (; next < number; next = after(base, NULL, next)) { // As the base's are
            const purr_heap *from = numbered(base, next);
            if (!blank(from)) purr_heap_copy(numbered_make(hs, next), from);
        }
        if (i == count) break;
        const purr_heap *from = numbered(base, number);
        if (!purr_heap_unpack_delta(numbered_make(hs, number), blank(from) ? NULL : from, d)) return false;
        next = number + 1u;
    }
    purr_heap *all = slot_heap(hs, 0);
    for (uint32_t slot = 0; all && slot < purr_heap_count; slot++) mark_pending(&all[slot]);
    return true;
}

uint64_t purr_heaps_used(const purr_heaps *hs)
{
    uint64_t used = 0;
    for (uint32_t number = 0; number < NUMBERS; number = after(hs, NULL, number)) {
        const purr_heap *heap = numbered(hs, number);
        if (heap) used += heap->most;
    }
    return used;
}

bool purr_heaps_pending(const purr_heaps *hs)
{
    bool pending = false;
    const purr_heap *all = slot_heap(hs, 0);
    for (uint32_t i = 0; all && i < purr_heap_count; i++) pending |= all[i].pending != 0 || all[i].runs_pending != 0;
    return pending;
}

uint32_t purr_heaps_pages(const purr_heaps *hs)
{
    uint32_t pages = 0;
    for (uint32_t number = 0; number < NUMBERS; number = after(hs, NULL, number)) {
        const purr_heap *heap = numbered(hs, number);
        for (uint32_t i = 0; heap && i < heap->pages; i++) pages += heap->page[i] != NULL;
    }
    return pages;
}

uint32_t purr_heaps_gone(const purr_heaps *hs)
{
    uint32_t gone = 0;
    for (uint32_t number = 0; number < NUMBERS; number = after(hs, NULL, number)) {
        const purr_heap *heap = numbered(hs, number);
        for (uint32_t i = 1; heap && i < heap->pages; i++) gone += heap->place[i].kind == PURR_PLACE_FREE;
    }
    return gone;
}

uint32_t purr_heaps_pages_apart(const purr_heaps *hs, const purr_heaps *other)
{
    uint32_t apart = 0;
    for (uint32_t number = 0; number < NUMBERS; number = after(hs, other, number)) {
        const purr_heap *heap = numbered(hs, number), *theirs = numbered(other, number);
        for (uint32_t i = 0; heap && i < heap->pages; i++) apart += !theirs || i >= theirs->pages || heap->page[i] != theirs->page[i];
    }
    return apart;
}

// Each slot's first heap's pages, then how many of its runs' heaps have handed
// anything out, and each of those with its run before it.

void purr_heaps_hash_pages(const purr_heaps *hs, purr_writer *w)
{
    for (uint32_t slot = 0; slot < purr_heap_count; slot++) {
        const purr_heap *first = slot_heap(hs, slot);
        purr_heap_hash_pages(first ? first : &nothing, w);
        uint32_t count = 0;
        for (uint32_t run = 1; run < PURR_HEAP_RUNS; run++) count += !blank(run_made(first, run));
        purr_write_varint(w, count);
        for (uint32_t run = 1; run < PURR_HEAP_RUNS; run++) {
            const purr_heap *heap = run_made(first, run);
            if (blank(heap)) continue;
            purr_write_varint(w, run);
            purr_heap_hash_pages(heap, w);
        }
    }
}

void purr_heaps_need_pages(const purr_heaps *base, purr_needs *n)
{
    for (uint32_t slot = 0; slot < purr_heap_count; slot++) {
        const purr_heap *first = slot_heap(base, slot);
        purr_heap_need_pages(first, n);
        const uint32_t count = purr_read_varint(&n->list);
        uint32_t past = 0; // Runs in order, each once
        for (uint32_t i = 0; i < count && !n->list.failed; i++) {
            const uint32_t run = purr_read_varint(&n->list);
            if (run <= past || run >= PURR_HEAP_RUNS) {
                n->list.failed = true;
                break;
            }
            past = run;
            const purr_heap *heap = run_made(first, run);
            purr_heap_need_pages(blank(heap) ? NULL : heap, n);
        }
    }
}

// ---------------------------------------------------------------------------
// The intake check (purr/intake.h): each heap's marks, and a handle's block

void purr_intake_refuse(purr_intake *in, const char *why, const uint64_t at)
{
    if (in->ok) {
        in->refused = why;
        in->refused_at = at;
    }
    in->ok = false;
}

// A mark for each 16 bytes, 64 to a word: the words of a page. A heap's pages go to purr_alloc_zeroed as its count,
// which checks the product with a page's bytes of marks, as a shift of the count on a 32-bit size_t (the web's) isn't.
#define MARKS_PER_PAGE ((size_t)1 << (PURR_HEAP_PAGE_SHIFT - 10u))

static void set_mark(uint64_t *marks, const uint64_t offset)
{
    marks[offset >> 10] |= UINT64_C(1) << (offset >> 4 & 63u);
}

static bool marked(const uint64_t *marks, const uint64_t offset)
{
    return marks[offset >> 10] >> (offset >> 4 & 63u) & 1u;
}

// Whether a free block is zeros past its link, as the heap hands it out again: a block freed is zeroed
// (free_block), and one packed whole comes back so, but a delta's pages are as their bytes say.
static bool zeros_past_link(const uint8_t *block, const uint32_t size)
{
    uint64_t any = 0;
    for (uint32_t at = 8u; at < size; at += 8u) {
        uint64_t word;
        memcpy(&word, block + at, sizeof word);
        any |= word;
    }
    return any == 0;
}

// A heap's marks: its free blocks and those waiting to be freed set, so a handle naming one is refused as one
// naming a block named already. chains_hold went through both as the heap was taken in, so each link is a block
// of its page, as many as aren't handed out. NULL, and the walk refused, where a free block isn't zeros.
static uint64_t *heap_marks(purr_intake *in, const purr_heap *h)
{
    uint64_t *marks = purr_alloc_zeroed(h->pages, MARKS_PER_PAGE * sizeof *marks);
    for (uint32_t i = 1; i < h->pages; i += span(h, i)) {
        const purr_heap_place pl = h->place[i];
        if (!is_class(pl.kind)) continue;
        const uint32_t shift = pl.kind + 3u;
        const uint8_t *data = purr_page_data(h->page[i]);
        uint32_t next = pl.free;
        for (uint32_t left = pl.made - pl.out; left && next; left--) {
            const uint32_t index = next - 1u;
            const uint8_t *block = data + ((size_t)index << shift);
            if (!zeros_past_link(block, 1u << shift)) {
                purr_intake_refuse(in, "a free block that isn't zeros", (uint64_t)i << PURR_HEAP_PAGE_SHIFT | (uint64_t)index << shift);
                free(marks);
                return NULL;
            }
            set_mark(marks, (uint64_t)i << PURR_HEAP_PAGE_SHIFT | (uint64_t)index << shift);
            next = (uint32_t)purr_block_next((const purr_block *)(const void *)block);
        }
    }
    for (uint64_t at = h->pending; at; at = purr_block_next(purr_heap_block(h, at))) set_mark(marks, at);
    return marks;
}

// The blocks a heap's assets know as asset lists' (purr_asset_validate_heap checked each is one, once): NULL for
// a heap with no assets.
static uint64_t *heap_leases(const purr_heap *h)
{
    const purr_asset_pool *pool = h->assets;
    if (!pool || !pool->count) return NULL;
    uint64_t *leases = purr_alloc_zeroed(h->pages, MARKS_PER_PAGE * sizeof *leases);
    for (uint32_t i = 0; i < pool->slots; i++) {
        const purr_asset_entry entry = pool->entries[i];
        for (uint32_t j = 0; entry.data && j < entry.users; j++) set_mark(leases, entry.blocks[j]);
    }
    return leases;
}

void purr_intake_begin(purr_intake *in, const purr_heaps *heaps)
{
    *in = (purr_intake){.heaps = heaps, .ok = true};
    if (!heaps || !slot_heap(heaps, 0)) return;
    in->numbers = NUMBERS;
    in->marks = purr_alloc_zeroed(in->numbers, sizeof *in->marks);
    in->leases = purr_alloc_zeroed(in->numbers, sizeof *in->leases);
    for (uint32_t number = 0; in->ok && number < in->numbers; number = after(heaps, NULL, number)) {
        const purr_heap *h = numbered(heaps, number);
        if (blank(h)) continue;
        in->marks[number] = heap_marks(in, h);
        in->leases[number] = heap_leases(h);
    }
}

bool purr_intake_take_in(purr_intake *in, const purr_heap *h, const uint32_t number, const uint64_t offset, const bool header,
                         purr_intake_block *out)
{
    if (!in->ok) return false;
    if (blank(h) || number >= in->numbers || !in->marks[number] || !block_starts(h, offset)) {
        purr_intake_refuse(in, "a handle that names no block of its heap", offset);
        return false;
    }
    uint64_t *marks = in->marks[number];
    const uint32_t at = (uint32_t)(offset >> PURR_HEAP_PAGE_SHIFT);
    const purr_heap_place pl = h->place[at];
    const purr_page *p = h->page[at];
    const uint32_t size_class = pl.kind == PURR_PLACE_BLOCK ? SMALL + pl.shift : pl.kind - 1u;
    const purr_block *b = (const purr_block *)(const void *)((const uint8_t *)purr_page_data(p)
                                                              + (size_t)(offset - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)));
    if (marked(marks, offset)) { // Which it is, from a header a free block has (a grid's chunk's is its cells)
        purr_intake_refuse(in, !header                ? "a chunk that's free, named already, or waiting to be freed"
                               : b->link & FREE_MARK ? "a handle that names a free block"
                                                     : "a handle that names a block named already, or waiting to be freed",
                           offset);
        return false;
    }
    if (header && purr_block_class(b) != size_class) {
        purr_intake_refuse(in, "a handle that names a block whose header isn't its own", offset);
        return false;
    }
    set_mark(marks, offset);
    in->named++;
    if (in->keeps) {
        if (in->names_count == in->names_room) {
            const uint32_t room = in->names_room ? in->names_room * 2u : 64u;
            in->names = purr_realloc(in->names, in->names_room * sizeof *in->names, room * sizeof *in->names);
            in->names_room = room;
        }
        in->names[in->names_count++] = (purr_intake_name){offset, number};
    }
    *out = (purr_intake_block){
        .b = b,
        .heap = h,
        .offset = offset,
        .number = number,
        .size_class = size_class,
        .room = ((uint64_t)16 << size_class) - sizeof(purr_block),
    };
    return true;
}

void purr_intake_forget(purr_intake *in, const uint32_t kept)
{
    for (uint32_t i = kept; i < in->names_count; i++) {
        const purr_intake_name n = in->names[i];
        in->marks[n.number][n.offset >> 10] &= ~(UINT64_C(1) << (n.offset >> 4 & 63u));
    }
    in->named -= in->names_count - kept;
    in->names_count = kept;
}

bool purr_intake_take(purr_intake *in, const purr_handle at, const uint32_t where, purr_intake_block *out)
{
    if (!in->ok) return false;
    // Its world and its owner the field's, and nothing between its run and its world
    const uint32_t id = (uint32_t)at & (PURR_HEAP_IDS - 1u);
    const uint32_t world = purr_handle_world(at);
    if (world != (where & PURR_WHERE_WORLD) || id != (where >> PURR_WHERE_HEAP_SHIFT & (PURR_HEAP_IDS - 1u))
        || (at >> (PURR_HANDLE_RUN_SHIFT + PURR_HEAP_RUN_BITS) & 7u) != 0) {
        purr_intake_refuse(in, world == PURR_IN_SCRATCH ? "a handle of the scratch area's, which no world holds"
                                                        : "a handle of another world's or another owner's memory than its field's",
                           at);
        return false;
    }
    const uint32_t number = purr_heap_slots[id] * PURR_HEAP_RUNS + ((uint32_t)(at >> PURR_HANDLE_RUN_SHIFT) & (PURR_HEAP_RUNS - 1u));
    return purr_intake_take_in(in, number < in->numbers ? numbered(in->heaps, number) : NULL, number, purr_handle_offset(at), true, out);
}

bool purr_intake_leased(const purr_intake *in, const purr_intake_block *k)
{
    const uint64_t *leases = in->leases[k->number];
    return leases && marked(leases, k->offset);
}

// The last refusal on this thread, for tests (purr_intake_last_refusal).
static PURR_THREAD_LOCAL const char *last_refused;
static PURR_THREAD_LOCAL uint64_t last_refused_at;

const char *purr_intake_last_refusal(uint64_t *at)
{
    const char *why = last_refused;
    if (at) *at = last_refused_at;
    last_refused = NULL;
    last_refused_at = 0;
    return why;
}

// With PURR_INTAKE_COUNTS set, a line at exit of what this process's intakes found:
// how many, how many refused, and the blocks handed out that nothing named, all told and
// in how many worlds. For finding which tests take a world in, and what their worlds hold.
static uint64_t intake_stats[6]; // Intakes, refused, blocks out, waiting, named, worlds with a block named by nothing

static void print_intake_stats(void)
{
    uint64_t n[6];
    for (int i = 0; i < 6; i++) n[i] = __atomic_load_n(&intake_stats[i], __ATOMIC_RELAXED);
    fprintf(stderr, "purr intake counts: %llu intakes, %llu refused; blocks out %llu, waiting to be freed %llu, named %llu, "
                    "named by nothing %llu, in %llu of the worlds\n",
            (unsigned long long)n[0], (unsigned long long)n[1], (unsigned long long)n[2], (unsigned long long)n[3],
            (unsigned long long)n[4], (unsigned long long)(n[2] - n[3] - n[4]), (unsigned long long)n[5]);
}

// 0: not wanted; 1: the counts; 2 (PURR_INTAKE_COUNTS=blocks): and each block named by nothing
static int intake_stats_wanted(void)
{
    static int wanted = -1; // -1 until looked at
    int now = __atomic_load_n(&wanted, __ATOMIC_ACQUIRE);
    if (now < 0) {
#ifdef PURR_REPLAY_REACTOR
        const char *asked = NULL; // The private verifier has no host environment.
#else
        const char *asked = getenv("PURR_INTAKE_COUNTS");
#endif
        const int found = !asked ? 0 : strcmp(asked, "blocks") == 0 ? 2 : 1;
        int expected = -1;
        if (__atomic_compare_exchange_n(&wanted, &expected, found, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            if (found) atexit(print_intake_stats);
            now = found;
        } else {
            now = expected;
        }
    }
    return now;
}

// With PURR_INTAKE_COUNTS=blocks, each block handed out that the walk didn't name, on stderr: its heap, its place,
// its header and its first bytes, for finding what holds it.
static void print_unnamed(const purr_intake *in)
{
    for (uint32_t number = 0; number < in->numbers; number = after(in->heaps, NULL, number)) {
        const purr_heap *h = numbered(in->heaps, number);
        const uint64_t *marks = in->marks[number];
        if (blank(h) || !marks) continue;
        for (uint32_t i = 1; i < h->pages; i += span(h, i)) {
            const purr_heap_place pl = h->place[i];
            const bool own = pl.kind == PURR_PLACE_BLOCK;
            const uint32_t blocks = own ? 1u : is_class(pl.kind) ? pl.made : 0u;
            const uint32_t size_class = own ? SMALL + pl.shift : pl.kind - 1u;
            for (uint32_t k = 0; k < blocks; k++) {
                const uint64_t offset = (uint64_t)i << PURR_HEAP_PAGE_SHIFT | (own ? 0u : (uint64_t)k << (size_class + 4u));
                if (marked(marks, offset)) continue;
                const purr_block *b = purr_heap_block(h, offset);
                const uint8_t *bytes = (const uint8_t *)(b + 1);
                const uint32_t room = (16u << size_class) - (uint32_t)sizeof *b;
                fprintf(stderr, "purr intake: named by nothing: heap %u, run %u, at 0x%llx, class %u, a %u, b %u:",
                        (unsigned)purr_heap_ids[number / PURR_HEAP_RUNS], (unsigned)(number % PURR_HEAP_RUNS), (unsigned long long)offset,
                        (unsigned)size_class, (unsigned)b->a, (unsigned)b->b);
                for (uint32_t j = 0; j < room && j < 32u; j++) fprintf(stderr, " %02x", bytes[j]);
                fprintf(stderr, "\n");
            }
        }
    }
}

bool purr_intake_reclaim(purr_intake *in, uint8_t *bytes, uint32_t *size, const uint32_t heap_at)
{
    if (!in->ok || !in->heaps || heap_at > *size) return false;
    bool changed = false;
    for (uint32_t number = 0; number < in->numbers; number = after(in->heaps, NULL, number)) {
        purr_heap *h = numbered(in->heaps, number);
        const uint64_t *marks = in->marks[number];
        if (!marks) continue;
        // Walk places, never the old frame's handles. Releasing the last block can retire a whole page,
        // so remember its span first. Free and pending blocks were marked before the walk.
        for (uint32_t i = 1; i < h->pages;) {
            const purr_heap_place pl = h->place[i];
            const uint32_t next = i + span(h, i);
            const bool own = pl.kind == PURR_PLACE_BLOCK;
            const uint32_t blocks = own ? 1u : is_class(pl.kind) ? pl.made : 0u;
            for (uint32_t k = 0; k < blocks; k++) {
                const uint64_t offset = (uint64_t)i << PURR_HEAP_PAGE_SHIFT | (own ? 0u : (uint64_t)k << (pl.kind + 3u));
                if (marked(marks, offset)) continue;
                if (in->leases[number] && marked(in->leases[number], offset)) {
                    const purr_block *b = purr_heap_block(h, offset);
                    purr_asset_drop(h, (const uint8_t *)(b + 1), offset);
                }
                purr_asset_origin_clear(h, offset);
                // A grid chunk uses its header for cells. The validated place gives the block's size.
                free_block(h, offset);
                set_mark(in->marks[number], offset); // The intake diagnostics now see a free block.
                changed = true;
            }
            i = next;
        }
    }
    if (!changed) return true;
    purr_writer out = {bytes, *size, heap_at, false, false};
    purr_heaps_pack(in->heaps, &out);
    if (out.overflow) return false;
    *size = out.size;
    return true;
}

bool purr_intake_end(purr_intake *in, purr_intake_counts *counts)
{
    purr_intake_counts kept;
    const int stats = intake_stats_wanted();
    if (stats == 2 && in->ok) print_unnamed(in);
    if (stats && !counts) counts = &kept;
    if (counts) {
        *counts = (purr_intake_counts){.named = in->named};
        for (uint32_t number = 0; number < in->numbers; number = after(in->heaps, NULL, number)) {
            const purr_heap *h = numbered(in->heaps, number);
            if (blank(h)) continue;
            for (uint32_t i = 1; i < h->pages; i += span(h, i)) {
                const purr_heap_place pl = h->place[i];
                counts->out += pl.kind == PURR_PLACE_BLOCK ? 1u : is_class(pl.kind) ? pl.out : 0u;
            }
            for (uint64_t at = h->pending; at; at = purr_block_next(purr_heap_block(h, at))) counts->waiting++;
        }
    }
    for (uint32_t i = 0; i < in->numbers; i++) {
        free(in->marks[i]);
        free(in->leases[i]);
    }
    free(in->marks);
    free(in->leases);
    free(in->names);
    in->names = NULL;
    in->names_count = in->names_room = 0;
    in->marks = in->leases = NULL;
    in->numbers = 0;
    if (!in->ok) {
        last_refused = in->refused;
        last_refused_at = in->refused_at;
    }
    if (stats) {
        const uint64_t add[6] = {1u, !in->ok, counts->out, counts->waiting, counts->named,
                                 in->ok && counts->out - counts->waiting > counts->named};
        for (int i = 0; i < 6; i++) __atomic_add_fetch(&intake_stats[i], in->ok || i < 2 ? add[i] : 0u, __ATOMIC_RELAXED);
    }
    return in->ok;
}
