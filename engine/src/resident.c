#if !defined(_WIN32) && !defined(__wasm__) && !defined(__APPLE__)
#define _DEFAULT_SOURCE
#endif

#include "purr/jobs.h"
#include "purr/resident.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif !defined(__wasm__)
#include <sys/mman.h>
#endif

// The address sanitizer stops what reads an arena's memory where it holds nothing, on every system: only Windows does by
// itself, as the others' memory reads as zeros from the start
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#endif
#endif
#if !defined(ASAN_POISON_MEMORY_REGION)
#define ASAN_POISON_MEMORY_REGION(at, bytes) ((void)(at), (void)(bytes))
#define ASAN_UNPOISON_MEMORY_REGION(at, bytes) ((void)(at), (void)(bytes))
#endif

// ---------------------------------------------------------------------------
// The arena's memory, and the allocator in it.
//
// The allocator's own state is in the arena's first page, so that a commit
// keeps it with the blocks and a restore brings it back with them: after a
// rollback the free lists are the ones the restored state had. Blocks under a
// page come from slabs, a page each, of one size class (64 bytes to 8 KiB,
// doubling), linked through their first 4 bytes as offsets from the base.
// Blocks of a page and more are runs of whole pages, bumped from the end of
// what's used, or taken from the runs freed (kept in a small table, joined
// with their neighbours). Nothing moves, and no block has a header: the
// library says a block's size when it frees it, as Box2D and Box3D do.

enum {
    CLASS_LEAST = 6,                          // 64 bytes
    CLASSES = PURR_ARENA_PAGE_SHIFT - CLASS_LEAST, // ...up to half a page
    FREE_RUNS = 256,
    MAGIC = 0x52455349,                       // "RESI"
    SAME = 3,                                 // Of a touched page: a commit found it as the world's page there is
    KEPT = 2,                                 // Of a page in `touched`: left out of the purr_arena_touch_all that comes next
};

typedef struct free_run {
    uint32_t page, pages;
} free_run;

// A state an arena held until another was put in its place
typedef struct evicted {
    uint64_t stamp, when;
} evicted;

enum { EVICTED = 8 };

// The first page.
typedef struct arena_header {
    uint32_t magic;
    uint32_t pages_used;            // The pages handed out so far, this one included
    uint32_t class_free[CLASSES];   // Free list heads: a block's offset, 0 for none
    uint32_t runs;
    free_run run[FREE_RUNS];
    uint8_t user[PURR_ARENA_USER];
} arena_header;

struct purr_arena {
    uint8_t *base;
    size_t bytes;      // Reserved
    size_t committed;  // Native: what's been asked of the system so far. Grown under the lock, and read by touch_range without it
    uint32_t pages;    // bytes / PURR_ARENA_PAGE
    uint64_t kind;
    char name[64];
    uint64_t stamp;
    uint32_t lock;
    uint8_t *touched;  // A byte a page, written from any thread
    purr_page **live;  // The page last committed or restored at each place, a reference each
    uint32_t number;   // Which of its kind's arenas, from 1: what pages copied out of it have in `first`
    bool idle;         // Let go of: it holds nothing, and its address waits for the next time one more is needed
    uint64_t used;     // When it was last asked for, by the kind's `asked`
    // The kind's other arenas after this one (purr_resident_arena_for). What follows is the first's alone
    purr_arena *next;
    uint64_t asked;
    evicted gone[EVICTED];
    uint32_t gone_next;
};

_Static_assert(sizeof(arena_header) <= PURR_ARENA_PAGE, "the allocator's state fits the first page");

static void lock(purr_arena *a)
{
    while (__atomic_exchange_n(&a->lock, 1u, __ATOMIC_ACQUIRE)) {
    }
}

static void unlock(purr_arena *a)
{
    __atomic_store_n(&a->lock, 0u, __ATOMIC_RELEASE);
}

static arena_header *header(const purr_arena *a)
{
    return (arena_header *)(void *)a->base;
}

_Noreturn static void out_of_room(const purr_arena *a)
{
    fprintf(stderr, "purr: the %s state ran out of its arena (%zu MiB)\n", a->name, a->bytes >> 20);
    fflush(stderr);
    abort();
}

static uint8_t *reserve(size_t bytes)
{
#if defined(_WIN32)
    return VirtualAlloc(NULL, bytes, MEM_RESERVE, PAGE_READWRITE);
#elif defined(__wasm__)
    // Linear memory, which the browser backs as it's touched: a page's worth over, so the base is on a page
    uint8_t *raw = purr_alloc(bytes + PURR_ARENA_PAGE);
    return (uint8_t *)(((uintptr_t)raw + PURR_ARENA_PAGE - 1u) & ~(uintptr_t)(PURR_ARENA_PAGE - 1u));
#else
    // mmap promises the system's page alignment, which can be smaller than
    // the 16 KiB pages the allocator promises for its large blocks.
    void *p = mmap(NULL, bytes + PURR_ARENA_PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED) return NULL;
    return (uint8_t *)(((uintptr_t)p + PURR_ARENA_PAGE - 1u) & ~(uintptr_t)(PURR_ARENA_PAGE - 1u));
#endif
}

// Native Windows reserves and commits apart; the others back pages as they're
// touched. The arena's memory is zero the first time it's touched everywhere.
static void commit_to(purr_arena *a, const size_t bytes)
{
    const size_t was = a->committed;
    if (bytes <= was) return;
#if defined(_WIN32)
    const size_t step = 1u << 20;
    const size_t to = (bytes + step - 1u) / step * step < a->bytes ? (bytes + step - 1u) / step * step : a->bytes;
    if (!VirtualAlloc(a->base + a->committed, to - a->committed, MEM_COMMIT, PAGE_READWRITE)) out_of_room(a);
    __atomic_store_n(&a->committed, to, __ATOMIC_RELAXED);
#else
    __atomic_store_n(&a->committed, bytes, __ATOMIC_RELAXED);
#endif
    ASAN_UNPOISON_MEMORY_REGION(a->base + was, a->committed - was);
}

// The pages the arena has ever used: none past them was touched or committed,
// so what goes through every page stops there and not where the reserve ends.
static uint32_t reached(const purr_arena *a)
{
    return (uint32_t)((a->committed + PURR_ARENA_PAGE - 1u) >> PURR_ARENA_PAGE_SHIFT);
}

static void touch_pages(purr_arena *a, const uint32_t first, const uint32_t end)
{
    for (uint32_t p = first; p < end; p++) __atomic_store_n(&a->touched[p], 1u, __ATOMIC_RELAXED);
}

// From any thread, while another's allocation may grow what's committed: it only grows, and is past every block this thread
// has already
static void touch_range(purr_arena *a, const size_t from, size_t bytes)
{
    const size_t committed = __atomic_load_n(&a->committed, __ATOMIC_RELAXED);
    if (bytes == 0 || from >= committed) return;
    if (bytes > committed - from) bytes = committed - from; // A range a library gets wrong ends where the arena's memory does
    touch_pages(a, (uint32_t)(from >> PURR_ARENA_PAGE_SHIFT), (uint32_t)((from + bytes - 1u) >> PURR_ARENA_PAGE_SHIFT) + 1u);
}

static void fresh(purr_arena *a)
{
    commit_to(a, PURR_ARENA_PAGE);
    arena_header *h = header(a);
    memset(h, 0, sizeof *h);
    h->magic = MAGIC;
    h->pages_used = 1;
    touch_pages(a, 0, 1);
}

static purr_arena *arena_new(const uint64_t kind, const char *name, const size_t bytes)
{
    purr_arena *a = purr_alloc_zeroed(1, sizeof *a);
    a->bytes = (bytes + PURR_ARENA_PAGE - 1u) / PURR_ARENA_PAGE * PURR_ARENA_PAGE;
    a->pages = (uint32_t)(a->bytes / PURR_ARENA_PAGE);
    a->base = reserve(a->bytes);
    if (!a->base) { // No address free for it
        free(a);
        return NULL;
    }
    a->touched = calloc(a->pages, 1);
    a->live = calloc(a->pages, sizeof *a->live);
    if (!a->touched || !a->live) purr_out_of_memory();
    a->kind = kind;
    snprintf(a->name, sizeof a->name, "%s", name);
    a->number = 1;
    ASAN_POISON_MEMORY_REGION(a->base, a->bytes);
    fresh(a);
    return a;
}

// Pages from the end of what's used: the first of them.
static uint32_t bump(purr_arena *a, const uint32_t pages)
{
    arena_header *h = header(a);
    if ((uint64_t)h->pages_used + pages > a->pages) out_of_room(a);
    const uint32_t first = h->pages_used;
    h->pages_used += pages;
    commit_to(a, (size_t)h->pages_used << PURR_ARENA_PAGE_SHIFT);
    return first;
}

static uint32_t take_run(purr_arena *a, const uint32_t pages)
{
    arena_header *h = header(a);
    uint32_t best = UINT32_MAX;
    for (uint32_t i = 0; i < h->runs; i++) {
        if (h->run[i].pages >= pages && (best == UINT32_MAX || h->run[i].pages < h->run[best].pages)) best = i;
    }
    if (best == UINT32_MAX) return bump(a, pages);
    const uint32_t first = h->run[best].page;
    h->run[best].page += pages;
    h->run[best].pages -= pages;
    if (h->run[best].pages == 0) h->run[best] = h->run[--h->runs];
    return first;
}

static void give_run(purr_arena *a, uint32_t page, uint32_t pages)
{
    arena_header *h = header(a);
    // Joined with the runs that end where it starts or start where it ends
    for (uint32_t i = 0; i < h->runs;) {
        if (h->run[i].page + h->run[i].pages == page) {
            page = h->run[i].page;
            pages += h->run[i].pages;
            h->run[i] = h->run[--h->runs];
        } else if (page + pages == h->run[i].page) {
            pages += h->run[i].pages;
            h->run[i] = h->run[--h->runs];
        } else {
            i++;
        }
    }
    if (page + pages == h->pages_used) { // At the end: what's used shrinks
        h->pages_used = page;
        return;
    }
    if (h->runs == FREE_RUNS) return; // Lost until the arena is empty again: a table this full is a leak of the library's
    h->run[h->runs].page = page;
    h->run[h->runs].pages = pages;
    h->runs++;
}

static uint32_t class_of(const size_t size)
{
    uint32_t k = 0;
    while (((size_t)1 << (CLASS_LEAST + k)) < size) k++;
    return k;
}

void *purr_arena_alloc(purr_arena *a, size_t size)
{
    if (size == 0) size = 1;
    lock(a);
    arena_header *h = header(a);
    size_t at;
    if (size > PURR_ARENA_PAGE / 2u) {
        const uint32_t pages = (uint32_t)((size + PURR_ARENA_PAGE - 1u) >> PURR_ARENA_PAGE_SHIFT);
        at = (size_t)take_run(a, pages) << PURR_ARENA_PAGE_SHIFT;
        size = (size_t)pages << PURR_ARENA_PAGE_SHIFT;
    } else {
        const uint32_t k = class_of(size);
        const size_t block = (size_t)1 << (CLASS_LEAST + k);
        if (!h->class_free[k]) { // A slab of them
            const size_t slab = (size_t)bump(a, 1) << PURR_ARENA_PAGE_SHIFT;
            uint32_t head = 0;
            for (size_t off = PURR_ARENA_PAGE - block; off >= block; off -= block) { // The first is handed out, the rest linked
                *(uint32_t *)(void *)(a->base + slab + off) = head;
                head = (uint32_t)(slab + off);
                if (off == block) break;
            }
            h->class_free[k] = head;
            touch_range(a, slab, PURR_ARENA_PAGE);
            at = slab;
        } else {
            at = h->class_free[k];
            h->class_free[k] = *(uint32_t *)(void *)(a->base + at);
        }
        size = block;
    }
    touch_pages(a, 0, 1);
    touch_range(a, at, size);
    unlock(a);
    return a->base + at;
}

void purr_arena_free(purr_arena *a, void *p, const size_t size)
{
    if (!p) return;
    const size_t at = (size_t)((uint8_t *)p - a->base);
    lock(a);
    arena_header *h = header(a);
    if (size > PURR_ARENA_PAGE / 2u) {
        give_run(a, (uint32_t)(at >> PURR_ARENA_PAGE_SHIFT), (uint32_t)((size + PURR_ARENA_PAGE - 1u) >> PURR_ARENA_PAGE_SHIFT));
    } else {
        const uint32_t k = class_of(size < 1u ? 1u : size);
        *(uint32_t *)p = h->class_free[k];
        h->class_free[k] = (uint32_t)at;
        touch_range(a, at, sizeof(uint32_t));
    }
    touch_pages(a, 0, 1);
    unlock(a);
}

void *purr_arena_realloc(purr_arena *a, void *p, const size_t old_size, const size_t size)
{
    void *q = purr_arena_alloc(a, size);
    if (p) {
        memcpy(q, p, old_size < size ? old_size : size);
        purr_arena_free(a, p, old_size);
    }
    return q;
}

bool purr_arena_holds(const purr_arena *a, const void *p)
{
    return (const uint8_t *)p >= a->base && (const uint8_t *)p < a->base + a->bytes;
}

void *purr_arena_user(purr_arena *a)
{
    touch_pages(a, 0, 1);
    return header(a)->user;
}

const void *purr_arena_user_read(const purr_arena *a)
{
    return header(a)->user;
}

uint64_t purr_arena_stamp(const purr_arena *a)
{
    return a->stamp;
}

void purr_arena_touch(purr_arena *a, const void *p, const size_t size)
{
    if (!purr_arena_holds(a, p)) return;
    touch_range(a, (size_t)((const uint8_t *)p - a->base), size);
}

void purr_arena_keep(purr_arena *a, const void *p, const size_t size)
{
    if (size <= PURR_ARENA_PAGE / 2u || !purr_arena_holds(a, p)) return; // In a slab, beside other blocks
    const size_t from = (size_t)((const uint8_t *)p - a->base);
    const uint32_t end = (uint32_t)((from + size - 1u) >> PURR_ARENA_PAGE_SHIFT) + 1u;
    for (uint32_t i = (uint32_t)(from >> PURR_ARENA_PAGE_SHIFT); i < end && i < header(a)->pages_used; i++) {
        if (!a->touched[i]) a->touched[i] = KEPT;
    }
}

void purr_arena_touch_all(purr_arena *a)
{
    for (uint32_t i = 0; i < header(a)->pages_used; i++) a->touched[i] = a->touched[i] == KEPT ? 0u : 1u;
}

size_t purr_arena_used(const purr_arena *a)
{
    return (size_t)header(a)->pages_used << PURR_ARENA_PAGE_SHIFT;
}

uint32_t purr_arena_pages(const purr_arena *a)
{
    return header(a)->pages_used;
}

uint32_t purr_arena_touched(const purr_arena *a)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < header(a)->pages_used; i++) n += a->touched[i] ? 1u : 0u;
    return n;
}

const void *purr_arena_page_at(const purr_arena *a, const uint32_t i)
{
    return a->base + ((size_t)i << PURR_ARENA_PAGE_SHIFT);
}

// ---------------------------------------------------------------------------
// Commits and restores.

static purr_resident_pages *pages_new(const uint32_t count)
{
    purr_resident_pages *t = purr_alloc_zeroed(1, sizeof *t + (size_t)count * sizeof(purr_page *));
    t->refs = 1;
    t->count = count;
    return t;
}

static void pages_release(purr_resident_pages *t)
{
    if (!t || __atomic_sub_fetch(&t->refs, 1u, __ATOMIC_ACQ_REL)) return; // (A world may be let go of on another thread)
    for (uint32_t i = 0; i < t->count; i++) purr_page_release(t->page[i], 1);
    free(t);
}

// A table of `count` pages this resident alone holds, with what it had.
static purr_resident_pages *pages_own(purr_resident *r, const uint32_t count)
{
    purr_resident_pages *old = r->pages;
    if (old && __atomic_load_n(&old->refs, __ATOMIC_ACQUIRE) == 1 && old->count == count) return old;
    purr_resident_pages *t = pages_new(count);
    const uint32_t keep = old ? (old->count < count ? old->count : count) : 0;
    for (uint32_t i = 0; i < keep; i++) {
        t->page[i] = old->page[i];
        if (t->page[i]) purr_page_retain(t->page[i]);
    }
    pages_release(old);
    r->pages = t;
    return t;
}

static void set_live(purr_arena *a, const uint32_t i, purr_page *p)
{
    if (a->live[i] == p) return;
    if (p) purr_page_retain(p);
    purr_page_release(a->live[i], 1);
    a->live[i] = p;
}

// Whether a snapshot has the state's page too. Without one the page is held by the state, and by the arena where
// it's the live one
static bool page_shared(const purr_arena *a, const uint32_t i, const purr_page *p)
{
    return purr_page_refs(p) > (a->live[i] == p ? 2u : 1u);
}

// A commit and a restore go through a big state's pages on the tick's threads, a run of pages a task: in a world of
// 10,000 bodies it's 4,500 pages, 70 MB, each way. The threads only read and copy bytes. Which page goes where, and
// every page taken or let go of, is the calling thread's.
#define RUN_PAGES 64u // 1 MiB a task, and the marks of a run in a cache line of their own
#define PAGE_WORK 2000u // A page compared or copied, a microsecond or two, as purrc reckons work

typedef struct page_run {
    purr_arena *a;
    const purr_resident_pages *t;
    uint32_t count;
} page_run;

static void over_pages(purr_arena *a, const purr_resident_pages *t, const uint32_t count, const uint32_t marked,
                       void (*work)(void *context, uint32_t task))
{
    page_run run = {a, t, count};
    if (marked) purr_parallel_for((count + RUN_PAGES - 1u) / RUN_PAGES, work, &run, (uint64_t)marked * PAGE_WORK);
}

static uint32_t run_end(const page_run *run, const uint32_t task)
{
    const uint32_t end = (task + 1u) * RUN_PAGES;
    return end < run->count ? end : run->count;
}

// The mark comes off each touched page a snapshot has that holds what the world's page there holds
static void unmark_same(void *context, const uint32_t task)
{
    const page_run *run = context;
    purr_arena *a = run->a;
    for (uint32_t i = task * RUN_PAGES, end = run_end(run, task); i < end; i++) {
        const purr_page *p = run->t->page[i];
        if (!a->touched[i] || !p || !page_shared(a, i, p)) continue;
        if (purr_same_bytes(a->base + ((size_t)i << PURR_ARENA_PAGE_SHIFT), purr_page_data(p), PURR_ARENA_PAGE)) a->touched[i] = SAME;
    }
}

static void copy_out(void *context, const uint32_t task)
{
    const page_run *run = context;
    purr_arena *a = run->a;
    for (uint32_t i = task * RUN_PAGES, end = run_end(run, task); i < end; i++) {
        if (!a->touched[i]) continue;
        memcpy(purr_page_data(run->t->page[i]), a->base + ((size_t)i << PURR_ARENA_PAGE_SHIFT), PURR_ARENA_PAGE);
        a->touched[i] = 0;
    }
}

static void copy_in(void *context, const uint32_t task)
{
    const page_run *run = context;
    purr_arena *a = run->a;
    for (uint32_t i = task * RUN_PAGES, end = run_end(run, task); i < end; i++) {
        if (!a->touched[i]) continue;
        memcpy(a->base + ((size_t)i << PURR_ARENA_PAGE_SHIFT), purr_page_data(run->t->page[i]), PURR_ARENA_PAGE);
        a->touched[i] = 0;
    }
}

static uint32_t commit_pages(purr_arena *a, purr_resident *r, const uint64_t stamp, const uint64_t digest, const bool changed)
{
    uint32_t copied = 0;
    const uint32_t used = header(a)->pages_used;
    purr_resident_pages *t = pages_own(r, used);
    // The pages of a run the library gave back are nobody's until it asks for them again, which touches them all:
    // the state has none there, as it has none past its end
    for (uint32_t k = 0; k < header(a)->runs; k++) {
        const free_run run = header(a)->run[k];
        for (uint32_t i = run.page; i < run.page + run.pages; i++) {
            a->touched[i] = 0;
            purr_page_release(t->page[i], 1);
            t->page[i] = NULL;
            set_live(a, i, NULL);
        }
    }
    // Touched says it may have been written, and a library says so of whole arrays where it can't say which
    // of their elements were (the bodies that never move, beside the ones that do): a page that holds what the
    // world's page there holds stays the world's, shared with its snapshots as it was, and nothing a restore
    // copies back
    if (changed) over_pages(a, t, used, purr_arena_touched(a), unmark_same);
    for (uint32_t i = 0; i < used; i++) {
        if (!a->touched[i]) continue;
        if (a->touched[i] == SAME) {
            a->touched[i] = 0;
        } else {
            purr_page *p = purr_page_take(PURR_ARENA_PAGE);
            purr_page_start(p, 1, PURR_ARENA_PAGE, a->number, 0);
            purr_page_release(t->page[i], 1);
            t->page[i] = p;
            copied++;
        }
        set_live(a, i, t->page[i]);
    }
    over_pages(a, t, used, copied, copy_out);
    const uint32_t end = reached(a);
    for (uint32_t i = used; i < end; i++) { // Pages the state gave back: whatever is there now is nobody's
        a->touched[i] = 0;
        set_live(a, i, NULL);
    }
    a->stamp = stamp;
    r->kind = a->kind;
    r->stamp = stamp;
    r->digest = digest;
    return copied;
}

void purr_arena_commit(purr_arena *a, purr_resident *r, const uint64_t stamp, const uint64_t digest)
{
    (void)commit_pages(a, r, stamp, digest, false);
}

uint32_t purr_arena_commit_changed(purr_arena *a, purr_resident *r, const uint64_t stamp, const uint64_t digest)
{
    return commit_pages(a, r, stamp, digest, true);
}

bool purr_arena_is(const purr_arena *a, const purr_resident *r)
{
    const purr_resident_pages *t = r->pages;
    if (!t) return false;
    const uint32_t end = reached(a);
    for (uint32_t i = 0; i < end; i++) {
        if (a->touched[i] || a->live[i] != (i < t->count ? t->page[i] : NULL)) return false;
    }
    for (uint32_t i = end; i < t->count; i++) {
        if (t->page[i]) return false; // Of a state bigger than any the arena has held
    }
    return true;
}

bool purr_arena_restore(purr_arena *a, const purr_resident *r)
{
    const purr_resident_pages *t = r->pages;
    const uint32_t count = t ? t->count : 0;
    bool others = false;
    uint32_t copies = 0, last = 0;
    for (uint32_t i = 0; i < count; i++) {
        purr_page *p = t->page[i];
        const bool differs = p && (a->live[i] != p || a->touched[i]);
        a->touched[i] = differs;
        set_live(a, i, p);
        if (!differs) continue;
        others |= p->first != a->number;
        copies++;
        last = i + 1u;
    }
    commit_to(a, (size_t)last << PURR_ARENA_PAGE_SHIFT);
    over_pages(a, t, last, copies, copy_in);
    const uint32_t end = reached(a);
    for (uint32_t i = count; i < end; i++) set_live(a, i, NULL);
    memset(a->touched, 0, end);
    if (!t) {
        fresh(a);
        a->touched[0] = 0;
        a->stamp = 0;
        return false;
    }
    a->stamp = r->stamp;
    return others;
}

uint32_t purr_arena_number(const purr_arena *a)
{
    return a->number;
}

uint32_t purr_arena_others(const purr_arena *a, purr_arena_range *out)
{
    uint32_t n = 0;
    for (const purr_arena *o = purr_resident_arena(a->kind); o; o = o->next) {
        if (o != a) out[n++] = (purr_arena_range){o->base, o->bytes};
    }
    return n;
}

int64_t purr_arena_differs(const purr_arena *a, const purr_resident *r)
{
    const purr_resident_pages *t = r->pages;
    const uint32_t count = t ? t->count : 0;
    for (uint32_t i = 0; i < count; i++) {
        if (!t->page[i] || t->page[i]->first != a->number) continue; // Another arena's has its pointers
        if (!purr_same_bytes(a->base + ((size_t)i << PURR_ARENA_PAGE_SHIFT), purr_page_data(t->page[i]), PURR_ARENA_PAGE)) return i;
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Kinds and the registry.

static purr_resident_kind kinds[PURR_RESIDENT_KINDS];
static char kind_names[PURR_RESIDENT_KINDS][64];
static uint32_t kind_count;
static purr_residents own_table; // A durable copy: an adopted local world may be cleared or freed
static purr_residents *table = &own_table;
// The one adopted before it, still held: a match's own, under that of the frames that show one of its older ticks. The
// host hands a new build the match's, so what's made meanwhile goes there too
static purr_residents *under;
static bool relinked[PURR_RESIDENT_KINDS]; // This build has taken the kind's arena over

uint64_t purr_resident_kind_of(const char *name)
{
    const uint64_t h = purr_hash(name, (uint32_t)strlen(name));
    return h ? h : 1u;
}

uint64_t purr_resident_register(const purr_resident_kind *kind)
{
    const uint64_t number = purr_resident_kind_of(kind->name);
    uint32_t i = 0;
    while (i < kind_count && purr_resident_kind_of(kinds[i].name) != number) i++;
    if (i == kind_count) {
        if (kind_count == PURR_RESIDENT_KINDS) {
            fprintf(stderr, "purr: can't add a %s resident; a process can have only %d kinds\n", kind->name, PURR_RESIDENT_KINDS);
            fflush(stderr);
            abort();
        }
        kind_count++;
    }
    kinds[i] = *kind;
    snprintf(kind_names[i], sizeof kind_names[i], "%s", kind->name);
    kinds[i].name = kind_names[i];
    return number;
}

static const purr_resident_kind *kind_at(const uint64_t number)
{
    for (uint32_t i = 0; i < kind_count; i++) {
        if (purr_resident_kind_of(kinds[i].name) == number) return &kinds[i];
    }
    return NULL;
}

static uint32_t collision_room;

void purr_collision_room_is(const uint32_t bytes)
{
    collision_room = bytes;
}

uint32_t purr_collision_room(void)
{
    return collision_room;
}

void purr_residents_adopt(purr_residents *t)
{
    if (!t) return;
    bool empty = true;
    for (uint32_t i = 0; i < PURR_RESIDENT_KINDS; i++) empty = empty && !t->arena[i];
    if (empty) {
        *t = own_table; // What this process has already is what the host keeps from here
    } else {
        // An arena this build has already stays its own: only one that another build left is taken over
        for (uint32_t i = 0; i < PURR_RESIDENT_KINDS; i++) relinked[i] = relinked[i] && own_table.arena[i] == t->arena[i];
        own_table = *t;
    }
    if (t == table) return;
    if (table != &own_table) under = table;
    table = t;
}

void purr_residents_release(purr_residents *t)
{
    if (table == t) {
        table = under ? under : &own_table;
        under = NULL;
    } else if (under == t) {
        under = NULL;
    }
}

// The kind's place in the registry, or the one it's to have
static uint32_t place_of(const uint64_t kind)
{
    uint32_t i = 0;
    while (i < PURR_RESIDENT_KINDS && own_table.arena[i] && own_table.kind[i] != kind) i++;
    if (i == PURR_RESIDENT_KINDS) {
        fprintf(stderr, "purr: can't add another resident's arena; a process can have only %d\n", PURR_RESIDENT_KINDS);
        fflush(stderr);
        abort();
    }
    return i;
}

purr_arena *purr_resident_arena(const uint64_t kind)
{
    const uint32_t i = place_of(kind);
    const purr_resident_kind *k = kind_at(kind);
    if (!own_table.arena[i]) {
        char name[64];
        snprintf(name, sizeof name, "%s", k ? k->name : "resident");
        own_table.kind[i] = kind;
        own_table.arena[i] = arena_new(kind, name, k && k->arena_bytes ? k->arena_bytes : PURR_ARENA_DEFAULT);
        if (!own_table.arena[i]) purr_out_of_memory();
        if (table != &own_table) *table = own_table;
        if (under) *under = own_table;
        relinked[i] = true;
    } else if (!relinked[i]) { // Made by another build of the library: it holds what that build left
        relinked[i] = true;
        if (k && k->relink) k->relink(k->context, own_table.arena[i]);
    }
    return own_table.arena[i];
}

// ---------------------------------------------------------------------------
// Several arenas of one kind.

static uint32_t arenas_most = PURR_ARENAS_MOST; // purr_resident_arenas_test
static bool arenas_turn;

enum {
    ASKED_AGAIN = 64,  // A state is missed if it's asked for within this many of the kind's asks after it was put out
    ASKED_LONG = 2048, // An arena nothing asked for in this many is let go of: some seconds of a match that predicts
    TURNS = 3,         // purr_resident_arenas_test's go round so many
    WORTH = 8,         // One more arena is worth its memory where at least one page in this many is copied without it
};

static bool page_differs(const purr_arena *a, const purr_resident *r, const uint32_t i)
{
    return r->pages->page[i] && (a->live[i] != r->pages->page[i] || a->touched[i]);
}

// Whether the state was here a moment ago, and putting it back costs a good part of it
static bool missed(purr_arena *first, const purr_arena *into, const purr_resident *r)
{
    if (!r->pages) return false;
    for (uint32_t k = 0; k < EVICTED; k++) {
        evicted *e = &first->gone[k];
        if (!e->when || e->stamp != r->stamp || first->asked - e->when > ASKED_AGAIN) continue;
        *e = (evicted){0};
        uint32_t copies = 0;
        for (uint32_t i = 0; i < r->pages->count; i++) copies += page_differs(into, r, i) ? 1u : 0u;
        return copies * WORTH >= r->pages->count;
    }
    return false;
}

// The arena holds nothing, and the system has its memory back but for the first page. Its address stays its own: pages that
// were copied out of it have pointers into it. One that's still used after that stops the program, there and then
static void let_go(purr_arena *a)
{
    const size_t held = a->committed;
    const uint32_t end = reached(a);
    for (uint32_t i = 0; i < end; i++) set_live(a, i, NULL);
    memset(a->touched, 0, end);
#if defined(_WIN32)
    if (VirtualFree(a->base, a->committed, MEM_DECOMMIT)) a->committed = 0;
#elif !defined(__wasm__)
    if (mmap(a->base, held, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) != MAP_FAILED) {
        a->committed = 0;
    }
    if (mprotect(a->base, a->bytes, PROT_NONE)) purr_out_of_memory();
    if (mprotect(a->base, PURR_ARENA_PAGE, PROT_READ | PROT_WRITE)) purr_out_of_memory();
#endif
    fresh(a);
#if defined(_WIN32)
    // (It commits more than the page at a time)
    if (VirtualFree(a->base + PURR_ARENA_PAGE, a->committed - PURR_ARENA_PAGE, MEM_DECOMMIT)) a->committed = PURR_ARENA_PAGE;
#endif
    // (What's past `held` is as arena_new left it: marking a whole arena takes the sanitizer longer than a tick)
    if (held > a->committed) ASAN_POISON_MEMORY_REGION(a->base + a->committed, held - a->committed);
    a->touched[0] = 0;
    a->stamp = 0;
    a->idle = true;
}

// One that was let go of is used again
static void open_again(purr_arena *a)
{
#if !defined(_WIN32) && !defined(__wasm__)
    if (mprotect(a->base, a->bytes, PROT_READ | PROT_WRITE)) purr_out_of_memory();
#endif
    a->idle = false;
}

// NULL if there's no address for one
static purr_arena *one_more(purr_arena *first)
{
    purr_arena *last = first, *idle = NULL;
    for (purr_arena *a = first; a; last = a, a = a->next) {
        if (a->idle && (!idle || a->used < idle->used)) idle = a;
    }
    if (idle && (!arenas_turn || last->number >= TURNS)) {
        open_again(idle);
        return idle;
    }
    last->next = arena_new(first->kind, first->name, first->bytes);
    if (last->next) last->next->number = last->number + 1u;
    return last->next;
}

purr_arena *purr_resident_arena_for(const uint64_t kind, const purr_resident *r)
{
    purr_arena *const first = purr_resident_arena(kind);
    const uint64_t now = ++first->asked;
    purr_arena *found = NULL, *oldest = NULL;
    uint32_t awake = 0;
    for (purr_arena *a = first; a; a = a->next) {
        if (a->idle) continue;
        awake++;
        if (!found && r->pages && a->stamp == r->stamp && purr_arena_is(a, r)) found = a;
        if (!oldest || a->used < oldest->used) oldest = a;
    }
    if (arenas_turn) {
        found = one_more(first);
        for (purr_arena *a = first; a; a = a->next) if (a != found && !a->idle) let_go(a);
        found->used = now;
        return found;
    }
    if (!found) {
        if (awake < arenas_most && missed(first, oldest, r)) found = one_more(first);
        if (!found) {
            found = oldest;
            if (found->stamp && found->stamp != r->stamp && !purr_arena_touched(found)) {
                first->gone[first->gone_next++ % EVICTED] = (evicted){found->stamp, now};
            }
        }
    }
    found->used = now;
    if (oldest != found && now - oldest->used > ASKED_LONG) let_go(oldest);
    return found;
}

void purr_resident_arenas_drop(const uint64_t kind)
{
    relinked[place_of(kind)] = true; // Nothing is left to take over: a library told of what goes would think it has it
    purr_arena *const first = purr_resident_arena(kind);
    for (purr_arena *a = first; a; a = a->next) if (!a->idle) let_go(a);
    open_again(first);
}

uint32_t purr_resident_arenas(const uint64_t kind, size_t *bytes)
{
    uint32_t awake = 0;
    if (bytes) *bytes = 0;
    for (const purr_arena *a = purr_resident_arena(kind); a; a = a->next) {
        if (a->idle) continue;
        awake++;
        if (bytes) *bytes += a->committed;
    }
    return awake;
}

void purr_resident_arenas_test(const uint32_t most, const bool turns)
{
    arenas_most = most && most < PURR_ARENAS_MOST ? most : PURR_ARENAS_MOST;
    arenas_turn = turns;
}

// ---------------------------------------------------------------------------
// The field.

void purr_resident_copy(purr_resident *to, const purr_resident *from)
{
    if (to == from) return;
    if (from->pages) __atomic_add_fetch(&from->pages->refs, 1u, __ATOMIC_RELAXED);
    pages_release(to->pages);
    *to = *from;
}

void purr_resident_free(purr_resident *r)
{
    pages_release(r->pages);
    memset(r, 0, sizeof *r);
}

#define RESIDENT_BASES UINT32_MAX
#define RESIDENT_PIECES (UINT32_MAX - 1u)
#define RESIDENT_SHORT (UINT32_MAX - 2u)
enum { SHORT_LEAST = 64 << 10 }; // Bytes to send, from which it's asked whether assets say them shorter
enum { SECTIONS_MOST = PURR_RESIDENT_CUTS + 1 };

// Canonical bytes cut into their sections: where each starts, and where the last ends
typedef struct sections {
    uint32_t count;
    uint32_t start[SECTIONS_MOST + 1];
} sections;

// The canonical bytes of the two states asked for last, so that asking a
// state's size and then writing it is one call of the library's, and so is a
// delta whose base's bytes were asked for before (purr/resident.h, The field
// in a delta).
typedef struct packed_state {
    purr_resident_pages *pages; // Retained: a commit parts from the cached table before it changes any page
    uint64_t kind, stamp, digest;
    purr_writer bytes;
    uint64_t used; // When it was last asked for, by `packed_clock`
    // Once asked for (`hashed`): the bytes' sections, each piece's hash in the sections' order (a section's first is
    // at `first`), and the hash of them all
    sections cut;
    uint32_t first[SECTIONS_MOST];
    uint64_t *piece;
    uint32_t piece_room;
    uint64_t hash;
    bool hashed;
    bool valid;
} packed_state;

static packed_state packed[2];
static uint64_t packed_clock;

static void packed_drop(packed_state *p)
{
    pages_release(p->pages);
    p->pages = NULL;
    p->valid = false;
}

static packed_state *packed_of(const purr_resident *r)
{
    for (uint32_t i = 0; i < 2u; i++) {
        packed_state *p = &packed[i];
        if (p->valid && p->pages == r->pages && p->kind == r->kind && p->stamp == r->stamp && p->digest == r->digest) return p;
    }
    return NULL;
}

// A state's canonical bytes: good until two other states' are asked for, or a state is packed whole
static const purr_writer *canonical(const purr_resident *r)
{
    packed_state *p = packed_of(r);
    if (p) {
        p->used = ++packed_clock;
        return &p->bytes;
    }
    p = !packed[0].valid || (packed[1].valid && packed[0].used < packed[1].used) ? &packed[0] : &packed[1];
    packed_drop(p);
    const purr_resident_kind *k = kind_at(r->kind);
    p->bytes.size = 0;
    p->bytes.overflow = false;
    p->bytes.grows = true;
    if (k && k->pack) k->pack(k->context, r, &p->bytes);
    if (!p->bytes.data) p->bytes.data = purr_alloc(1); // Nothing: still a cache entry
    p->pages = r->pages;
    if (p->pages) __atomic_add_fetch(&p->pages->refs, 1u, __ATOMIC_RELAXED);
    p->kind = r->kind;
    p->stamp = r->stamp;
    p->digest = r->digest;
    p->used = ++packed_clock;
    p->hashed = false;
    p->valid = true;
    return &p->bytes;
}

uint32_t purr_resident_packed_size(const purr_resident *r)
{
    const uint32_t bytes = r->kind ? canonical(r)->size : 0;
    return 8u + 4u + bytes; // The kind, the size, the bytes
}

// Packed whole, a state's bytes are let go of, and with nothing packed, every state's: a table kept is pages kept
void purr_resident_pack(const purr_resident *r, purr_writer *w)
{
    purr_write_u64(w, r->kind);
    if (!r->kind) {
        purr_write_u32(w, 0);
        packed_drop(&packed[0]);
        packed_drop(&packed[1]);
        return;
    }
    const purr_writer *c = canonical(r);
    purr_write_u32(w, c->size);
    purr_write_bytes(w, c->data, c->size);
    packed_drop(packed_of(r));
}

// The state `size` canonical bytes are of, into `r`, which is zeroed but for its kind
static bool unpack_bytes(purr_resident *r, const uint8_t *bytes, const uint32_t size)
{
    const purr_resident_kind *k = kind_at(r->kind);
    if (!k || !k->unpack) {
        fprintf(stderr, "purr: a world has resident state of a kind this build doesn't have (%016llx), so it's left empty\n",
                (unsigned long long)r->kind);
        return true;
    }
    purr_reader rd = {bytes, size, 0, false};
    return k->unpack(k->context, r, &rd, size);
}

bool purr_resident_unpack(purr_resident *r, purr_reader *rd)
{
    const uint64_t kind = purr_read_u64(rd);
    const uint32_t size = purr_read_u32(rd);
    if (rd->failed || size > rd->size - rd->at) return false;
    pages_release(r->pages);
    memset(r, 0, sizeof *r);
    r->kind = kind;
    if (!kind) return true;
    const uint8_t *bytes = rd->data + rd->at;
    rd->at += size;
    return unpack_bytes(r, bytes, size);
}

// ---------------------------------------------------------------------------
// The field in a delta (purr/resident.h).
//
// After the kind, 32 bits: the size of the canonical bytes that follow, whole, as purr_resident_pack writes them;
// or one of three numbers no size is.
//
// - RESIDENT_BASES: the state is the base's. Nothing follows.
// - RESIDENT_PIECES: a hash of the canonical bytes (by their pieces: pieces_hash), how many sections they're in,
//   each section's size as a region of 4 bytes, the end of those, and each section's bytes as regions of
//   PURR_RESIDENT_PIECE, against the base's piece in the same place of the same section, and the end of those. A
//   region goes as any region of a delta does.
// - RESIDENT_SHORT: a hash of the canonical bytes (pieces_hash), their size, then how many bytes follow and those,
//   from which the kind makes them with the assets both have (purr_resident_kind.shorten).

static void sections_of(const purr_resident_kind *k, const uint8_t *bytes, const uint32_t size, sections *s)
{
    s->count = 1;
    s->start[0] = 0;
    if (k && k->cuts && size) {
        uint32_t cuts[PURR_RESIDENT_CUTS];
        uint32_t n = k->cuts(k->context, bytes, size, cuts, PURR_RESIDENT_CUTS);
        if (n > PURR_RESIDENT_CUTS) n = 0;
        for (uint32_t i = 0; i < n; i++) {
            if (cuts[i] < s->start[s->count - 1u] || cuts[i] > size) { // Out of order, or past the end: one section
                s->count = 1;
                break;
            }
            s->start[s->count++] = cuts[i];
        }
    }
    s->start[s->count] = size;
}

static uint32_t section_size(const sections *s, const uint32_t i)
{
    return i < s->count ? s->start[i + 1u] - s->start[i] : 0u;
}

static uint32_t pieces_in(const uint32_t size, const uint32_t piece)
{
    return size / piece + (size % piece != 0);
}

// How much there is of the piece that starts `at` bytes into a section of `size`: none past its end
static uint32_t piece_size(const uint32_t size, const uint64_t at, const uint32_t piece)
{
    if (at >= size) return 0u;
    return size - at < piece ? size - (uint32_t)at : piece;
}

// A piece's hash, and a section's size's, for the list a receiver answers: with the kind in it, so that a base
// with a state of another kind has none of them
static uint64_t of_kind(const uint64_t kind, const uint64_t h)
{
    return purr_hash_end(purr_hash_more(purr_hash_more(PURR_HASH_START, &kind, sizeof kind), &h, sizeof h));
}

static uint64_t piece_hash(const uint64_t kind, const void *data, const uint32_t size)
{
    return of_kind(kind, purr_hash_wide(data, size));
}

// The hash of canonical bytes in their sections: of how many sections there are, each one's size and each of its
// pieces' hashes, so that the bytes are gone through once for the whole's and the pieces'. The pieces' go to
// `piece`, where there is one.
static uint64_t pieces_hash(const uint8_t *bytes, const sections *s, uint64_t *piece)
{
    uint64_t h = purr_hash_more(PURR_HASH_START, &s->count, sizeof s->count);
    for (uint32_t i = 0; i < s->count; i++) {
        const uint32_t size = section_size(s, i);
        h = purr_hash_more(h, &size, sizeof size);
        for (uint32_t at = 0; at < size; at += PURR_RESIDENT_PIECE) {
            const uint64_t p = purr_hash_wide(bytes + s->start[i] + at, piece_size(size, at, PURR_RESIDENT_PIECE));
            if (piece) *piece++ = p;
            h = purr_hash_more(h, &p, sizeof p);
        }
    }
    return purr_hash_end(h);
}

// A state's canonical bytes with their sections and hashes, worked out once while the bytes are kept: a state that
// is listed and then sent is asked them twice, and so is a base asked whether it is the state and then for its
// pieces
static const packed_state *hashed(const purr_resident *r)
{
    (void)canonical(r);
    packed_state *p = packed_of(r);
    if (p->hashed) return p;
    sections_of(kind_at(r->kind), p->bytes.data, p->bytes.size, &p->cut);
    uint32_t pieces = 0;
    for (uint32_t s = 0; s < p->cut.count; s++) {
        p->first[s] = pieces;
        pieces += pieces_in(section_size(&p->cut, s), PURR_RESIDENT_PIECE);
    }
    if (pieces > p->piece_room) {
        free(p->piece);
        p->piece = purr_alloc((size_t)pieces * sizeof *p->piece);
        p->piece_room = pieces;
    }
    p->hash = pieces_hash(p->bytes.data, &p->cut, p->piece);
    p->hashed = true;
    return p;
}

// The state by the assets the receiver has too, where that's fewer than the `otherwise` bytes it goes as if not
static bool pack_short(const purr_resident *r, purr_delta_writer *d, const uint64_t otherwise)
{
    const purr_resident_kind *k = kind_at(r->kind);
    if (!d->assets || !k || !k->shorten || !k->lengthen || otherwise < SHORT_LEAST) return false;
    const purr_writer *c = canonical(r);
    purr_writer w = {.grows = true};
    const bool shorter = k->shorten(k->context, c->data, c->size, &w) && !w.overflow && w.size < otherwise;
    if (shorter) {
        purr_write_u32(&d->bytes, RESIDENT_SHORT);
        purr_write_u64(&d->bytes, hashed(r)->hash);
        purr_write_u32(&d->bytes, c->size);
        purr_write_u32(&d->bytes, w.size);
        purr_write_bytes(&d->bytes, w.data, w.size);
    }
    free(w.data);
    return shorter;
}

static bool unpack_short(purr_resident *r, purr_delta_reader *d)
{
    const purr_resident_kind *k = kind_at(r->kind);
    const uint64_t whole = purr_read_u64(&d->bytes);
    const uint32_t size = purr_read_u32(&d->bytes);
    const uint32_t n = purr_read_u32(&d->bytes);
    const uint8_t *bytes = purr_read_bytes(&d->bytes, n);
    if (d->bytes.failed || !bytes || !k || !k->lengthen) return false;
    if (!purr_budget_take(size)) return false;
    purr_reader rd = {bytes, n, 0, false};
    purr_writer w = {.data = purr_alloc(size ? size : 1u), .capacity = size}; // No more than it says
    bool ok = k->lengthen(k->context, &rd, &w) && !rd.failed && !w.overflow && w.size == size;
    if (ok) {
        sections cut;
        sections_of(k, w.data, size, &cut);
        ok = pieces_hash(w.data, &cut, NULL) == whole && unpack_bytes(r, w.data, size);
    }
    free(w.data);
    return ok;
}

void purr_resident_pack_delta(const purr_resident *r, const purr_resident *base, purr_delta_writer *d)
{
    const bool based = d->xor && base && base->kind == r->kind; // A base both have, with a state of this kind
    if (!r->kind || (!based && !d->by_need)) { // No state, or nothing to make it from: whole
        if (r->kind && d->assets) {
            const uint32_t size = canonical(r)->size;
            const uint32_t from = d->bytes.size;
            purr_write_u64(&d->bytes, r->kind);
            if (pack_short(r, d, size)) {
                packed_drop(packed_of(r));
                return;
            }
            d->bytes.size = from;
        }
        purr_resident_pack(r, &d->bytes);
        return;
    }
    purr_write_u64(&d->bytes, r->kind);
    // The state the base has. A receiver says so of its own base, by the bytes (the first thing it was asked,
    // and then the only one). Of a base both have it's seen: the same table of pages is the same state, a
    // table being written only while one world has it. Two tables are compared by their bytes, below, whatever
    // their stamps and digests say: a digest covers what a library chose to have the match agree on.
    if (d->by_need ? !purr_delta_lacks(d) : base->pages == r->pages && base->stamp == r->stamp && base->digest == r->digest) {
        purr_write_u32(&d->bytes, RESIDENT_BASES);
        return;
    }
    const purr_resident_kind *k = kind_at(r->kind);
    // The base's bytes and then this state's: both are kept (canonical), the base's being the one asked for last
    const uint8_t *was = NULL;
    sections had = {0};
    if (based) {
        const purr_writer *b = canonical(base);
        was = b->data;
        sections_of(k, was, b->size, &had);
    }
    const purr_writer *c = canonical(r);
    sections now;
    sections_of(k, c->data, c->size, &now);
    // What the receiver said of each region, asked before any is written: where it has none of them the bytes
    // go whole, as they go with no base, at what that costs
    bool *lacks = NULL;
    if (d->by_need) {
        uint32_t regions = now.count;
        for (uint32_t s = 0; s < now.count; s++) regions += pieces_in(section_size(&now, s), PURR_RESIDENT_PIECE);
        uint32_t lacking = 0;
        lacks = purr_alloc(regions);
        for (uint32_t i = 0; i < regions; i++) {
            lacks[i] = purr_delta_lacks(d);
            lacking += lacks[i] ? 1u : 0u;
        }
        if (pack_short(r, d, (uint64_t)lacking * PURR_RESIDENT_PIECE)) {
            free(lacks);
            return;
        }
        if (lacking == regions) {
            purr_write_u32(&d->bytes, c->size);
            purr_write_bytes(&d->bytes, c->data, c->size);
            free(lacks);
            return;
        }
    }
    purr_write_u32(&d->bytes, RESIDENT_PIECES);
    purr_write_u64(&d->bytes, hashed(r)->hash);
    purr_delta_number(d, now.count);
    uint32_t region = 0;
    for (uint32_t s = 0; s < now.count; s++) {
        const uint32_t size = section_size(&now, s);
        const uint32_t before = section_size(&had, s);
        const bool there = s < had.count;
        if (lacks) purr_delta_asked(d, &size, sizeof size, lacks[region++]);
        else purr_delta_region(d, &size, sizeof size, there ? &before : NULL, there ? (uint32_t)sizeof before : 0u, false, 0u);
    }
    purr_delta_close(d);
    for (uint32_t s = 0; s < now.count; s++) {
        const uint32_t size = section_size(&now, s);
        const uint32_t before = section_size(&had, s);
        for (uint32_t at = 0; at < size; at += PURR_RESIDENT_PIECE) {
            const uint8_t *piece = c->data + now.start[s] + at;
            const uint32_t n = piece_size(size, at, PURR_RESIDENT_PIECE);
            const uint32_t m = piece_size(before, at, PURR_RESIDENT_PIECE);
            if (lacks) purr_delta_asked(d, piece, n, lacks[region++]);
            else purr_delta_region(d, piece, n, m ? was + had.start[s] + at : NULL, m, false, 0u);
        }
    }
    purr_delta_close(d);
    free(lacks);
}

bool purr_resident_unpack_delta(purr_resident *r, const purr_resident *base, purr_delta_reader *d)
{
    const uint64_t kind = purr_read_u64(&d->bytes);
    const uint32_t mode = purr_read_u32(&d->bytes);
    if (d->bytes.failed) return false;
    pages_release(r->pages);
    memset(r, 0, sizeof *r);
    r->kind = kind;
    if (!kind) return mode == 0u;
    if (mode == RESIDENT_BASES) { // The base's state, and its pages: nothing is made again
        if (!base || base->kind != kind) return false;
        purr_resident_copy(r, base);
        return true;
    }
    if (mode == RESIDENT_SHORT) return unpack_short(r, d);
    if (mode != RESIDENT_PIECES) { // Whole: that many bytes, as purr_resident_unpack reads them
        if (mode > d->bytes.size - d->bytes.at) return false;
        const uint8_t *bytes = d->bytes.data + d->bytes.at;
        d->bytes.at += mode;
        return unpack_bytes(r, bytes, mode);
    }
    const uint64_t whole = purr_read_u64(&d->bytes);
    sections now = {.count = purr_delta_get_number(d)};
    if (d->bytes.failed || now.count == 0 || now.count > SECTIONS_MOST) return false;
    const purr_resident_kind *k = kind_at(kind);
    const uint8_t *was = NULL;
    uint32_t was_size = 0;
    sections had = {0};
    if (base && base->kind == kind) {
        const purr_writer *b = canonical(base); // Kept until this returns: no other state's are asked for below
        was = b->data;
        was_size = b->size;
        sections_of(k, was, was_size, &had);
    }
    // No more than the kind's arena holds four times over, which no state's canonical bytes come to, and no more
    // pieces than the base has and the delta has bytes left for (a piece that isn't the base's takes two bytes
    // of the delta at the least): what is put together is bounded by what was sent
    uint64_t most = 4u * (uint64_t)(k && k->arena_bytes ? k->arena_bytes : PURR_ARENA_DEFAULT);
    if (most > UINT32_MAX) most = UINT32_MAX;
    uint64_t total = 0;
    uint64_t pieces = 0;
    bool ok = true;
    for (uint32_t s = 0; ok && s < now.count; s++) {
        uint32_t size = 0;
        const uint32_t before = section_size(&had, s);
        const bool there = s < had.count;
        ok = purr_delta_get(d, &size, sizeof size, there ? &before : NULL, there ? (uint32_t)sizeof before : 0u);
        now.start[s] = (uint32_t)total;
        total += size;
        pieces += pieces_in(size, PURR_RESIDENT_PIECE);
        ok = ok && total <= most;
    }
    ok = ok && purr_delta_closed(d);
    ok = ok && pieces <= (uint64_t)pieces_in(was_size, PURR_RESIDENT_PIECE) + had.count + (d->bytes.size - d->bytes.at) / 2u;
    if (!ok || !purr_budget_take(total)) return false;
    now.start[now.count] = (uint32_t)total;
    uint8_t *bytes = purr_alloc(total ? (size_t)total : 1u);
    for (uint32_t s = 0; ok && s < now.count; s++) {
        const uint32_t size = section_size(&now, s);
        const uint32_t before = section_size(&had, s);
        for (uint32_t at = 0; ok && at < size; at += PURR_RESIDENT_PIECE) {
            const uint32_t m = piece_size(before, at, PURR_RESIDENT_PIECE);
            ok = purr_delta_get(d, bytes + now.start[s] + at, piece_size(size, at, PURR_RESIDENT_PIECE),
                                m ? was + had.start[s] + at : NULL, m);
        }
    }
    // The world's hash covers the stamp and the digest, which the library makes of what it's given: these bytes
    // are the ones that were sent before it's given them
    ok = ok && purr_delta_closed(d) && pieces_hash(bytes, &now, NULL) == whole;
    if (ok) {
        // The base's own bytes, from another table of pages than the sender's base had: its state, and its pages
        if (was && total == was_size && purr_same_bytes(bytes, was, (size_t)total)) purr_resident_copy(r, base);
        else ok = unpack_bytes(r, bytes, (uint32_t)total);
    }
    free(bytes);
    return ok;
}

// The list a receiver answers (purr_world_hash_pages): how many states (none, or one), the state's hash (of its
// sections' sizes and its pieces' hashes: pieces_hash), how many sections and each one's size's hash, then how
// many pieces each section has and each piece's hash. The canonical bytes stay kept, with these: the delta of the
// same state is asked for next.
void purr_resident_hash_pages(const purr_resident *r, purr_writer *w)
{
    if (!r->kind) {
        purr_write_varint(w, 0);
        return;
    }
    purr_write_varint(w, 1);
    const packed_state *p = hashed(r);
    purr_write_u64(w, of_kind(r->kind, p->hash));
    purr_write_varint(w, p->cut.count);
    for (uint32_t s = 0; s < p->cut.count; s++) {
        const uint32_t size = section_size(&p->cut, s);
        purr_write_u64(w, piece_hash(r->kind, &size, sizeof size));
    }
    for (uint32_t s = 0; s < p->cut.count; s++) {
        const uint32_t pieces = pieces_in(section_size(&p->cut, s), PURR_RESIDENT_PIECE);
        purr_write_varint(w, pieces);
        for (uint32_t i = 0; i < pieces; i++) purr_write_u64(w, of_kind(r->kind, p->piece[p->first[s] + i]));
    }
}

// ...and what a base says of it (purr_world_need_pages), by its own state's canonical bytes: a receiver's world
// is one that may have gone its own way, and what its stamp and digest say is what a world's hash says, which is
// what sent it here. Of the state listed, that it has it, and nothing of what follows in the list: the delta has
// none of it (RESIDENT_BASES). Of another, each section's size and each piece, by its own in the same place.
void purr_resident_need_pages(const purr_resident *base, purr_needs *n)
{
    const uint32_t states = purr_needs_count(n);
    if (!states) return; // No state: nothing was listed
    const packed_state *b = base->kind ? hashed(base) : NULL;
    const uint32_t had = b ? b->cut.count : 0u;
    const bool has = purr_needs_put(n, b != NULL, b ? of_kind(base->kind, b->hash) : 0u);
    for (uint32_t i = 1; i < states; i++) (void)purr_needs_put(n, false, 0u); // (A list this build didn't write)
    const uint32_t count = purr_needs_count(n);
    for (uint32_t s = 0; s < count; s++) {
        const uint32_t before = s < had ? section_size(&b->cut, s) : 0u;
        if (has) purr_needs_skip(n);
        else (void)purr_needs_put(n, s < had, s < had ? piece_hash(base->kind, &before, sizeof before) : 0u);
    }
    for (uint32_t s = 0; s < count; s++) {
        const uint32_t mine = s < had ? pieces_in(section_size(&b->cut, s), PURR_RESIDENT_PIECE) : 0u;
        const uint32_t pieces = purr_needs_count(n);
        for (uint32_t i = 0; i < pieces; i++) {
            if (has) purr_needs_skip(n);
            else (void)purr_needs_put(n, i < mine, i < mine ? of_kind(base->kind, b->piece[b->first[s] + i]) : 0u);
        }
    }
}

void purr_resident_pieces(const purr_resident *r, const purr_resident *base, const uint32_t piece, uint32_t *pieces,
                          uint32_t *differ, uint64_t *bytes)
{
    *pieces = *differ = 0;
    *bytes = 0;
    if (!r->kind || !piece) return;
    const purr_resident_kind *k = kind_at(r->kind);
    const uint8_t *was = NULL;
    sections had = {0};
    if (base && base->kind == r->kind) {
        const purr_writer *b = canonical(base);
        was = b->data;
        sections_of(k, was, b->size, &had);
    }
    const purr_writer *c = canonical(r);
    sections now;
    sections_of(k, c->data, c->size, &now);
    for (uint32_t s = 0; s < now.count; s++) {
        const uint32_t size = section_size(&now, s);
        const uint32_t before = section_size(&had, s);
        for (uint32_t at = 0; at < size; at += piece) {
            const uint32_t n = piece_size(size, at, piece);
            ++*pieces;
            if (piece_size(before, at, piece) == n && purr_same_bytes(c->data + now.start[s] + at, was + had.start[s] + at, n)) continue;
            ++*differ;
            *bytes += n;
        }
    }
}
