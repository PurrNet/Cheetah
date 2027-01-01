#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Storage of each thread's own, for state code on several threads keeps
// apart (the scratch area, the heaps code runs with, the task running).
#if defined(__wasm__) && !defined(__wasm_atomics__)
#define PURR_THREAD_LOCAL // Web builds without threads
#else
#define PURR_THREAD_LOCAL _Thread_local
#endif

// Pages: the memory a world keeps its data in (its archetypes' columns, its
// entity table and its heap), shared with its snapshots until one of them
// changes it.
//
// A snapshot (purr_world_copy) points at the world's pages rather than copying
// them. Whoever changes a shared page first gets a copy of their own
// (purr_page_own), so a world and its snapshots only cost the memory of what's
// different between them. A page also keeps the hash of its contents until it
// changes, so hashing a world only reads what changed since it was last
// hashed.
//
// Pages hold plain data, with no pointers, and the world and its snapshots
// are used from one thread at a time, but for their references (below), which
// one world's being let go of on another thread may change meanwhile.

typedef struct purr_page {
    uint32_t refs;   // References to it: one from each world or snapshot that has it, or more (see purr_heap)
    uint32_t size;   // Bytes after the header
    uint32_t first;  // A heap's: where it starts, in pages. An arena's: which of its kind's (purr/resident.h)
    uint32_t hashed; // The bytes `hash` covers, or UINT32_MAX until it's hashed again
    uint64_t hash;
    // 0, but while a chunk's rows are written in pieces (purr_table_lanes_begin_pieces): the page this one
    // takes the place of, as a number
    uint64_t was;
    // Where it was written (Lines written, below): since `hash` was made, its lines written; and when it was
    // made, the hash before it and the lines written between the two. This machine's alone, never hashed, packed
    // or sent
    uint64_t written;
    uint64_t before;
    uint64_t wrote;
    // A heap's page of blocks of one size: they're 1 << grain bytes, so a write says its block's lines; 0 for any
    // other page, where a write that doesn't say which bytes says all of them. With the rest, it keeps the data a
    // multiple of 16 bytes in from the header's start, as malloc's is
    uint32_t grain;
    // Which hash of it `hash` is, of all the hashes this process made of pages (Versions, below): the low half
    // of its number. This machine's alone too
    uint32_t version;
} purr_page;
_Static_assert(sizeof(purr_page) % 16u == 0, "a page's data starts 16-byte aligned");

// ---------------------------------------------------------------------------
// Lines written
//
// A page is 64 lines, each a 64th of it (a page whose size isn't a power of
// two of 64 bytes or more has every write say all of them). What it keeps of
// where it was written, for code that keeps something worked out from a few
// of its bytes and wants to know whether those changed, without reading them:
//
// - `written`: the lines written since `hash` was made, or, while it's out of
//   date (`hashed` UINT32_MAX), since the hash it had before. Every write
//   says its lines (purr_page_wrote), or all of them (purr_page_dirty, and
//   anything that only makes `hashed` UINT32_MAX, which hashing takes as all).
// - When a hash is made of it (purr_page_hash), `before` is the hash it had and
//   `wrote` what `written` was, and `written` starts again: so its bytes are
//   those that hashed to `before` but in the lines of `wrote`.
// - A copy (purr_page_copy and the ways of owning a page) has the hash of what
//   it was copied from as its own, and its `written`, with the lines of what
//   isn't copied: the copy's bytes are as that hash's but there too.
// - A new page, or one whose bytes are set some other way, has all of them.
//
// purr_page_same_since says it, for whoever kept the hash a page had: a hash
// is of its bytes (the same bytes the same hash, as hashes are taken
// everywhere a world is compared), so whichever page or world that hash was
// kept of, and however many copies and worlds lie between, bytes in no line of
// `wrote` are those it was kept of. None of it is part of a world's state.

#define PURR_PAGE_ALL_LINES UINT64_MAX

// ---------------------------------------------------------------------------
// Versions
//
// Every hash made of a page (purr_page_hash, of one whose hash was out of
// date) has a number of its own, counted over every page of the process: the
// page's version until it's hashed again. A hash says what a page holds; a
// version says which writing of it this is. So for code that keeps something
// worked out from a page and from state that isn't in it:
//
// - While a page has the version it was kept by, nothing has written it since:
//   not even the bytes it had, which leave the hash as it was. A page written
//   and hashed again has another version, and so has a copy of it that was
//   written (a copy starts out of date).
// - A page and its version together name one hash and no other, on this world
//   or any other of the process, however memory is handed out again: a page
//   that takes the place of one that was let go of, where it was, is hashed
//   later and so is a later version.
// - A world set back to a snapshot has the snapshot's pages, with the versions
//   they had: whatever was kept by a version is true of every world that has
//   the page at it, or of none.
//
// The page keeps the low half of the number, and purr_page_version makes the
// whole of it from the count as it stands: the latest hash with that low
// half. One made more than 2^32 hashes ago reads as a later version than it
// was kept by, which costs whoever kept it the work again and nothing else;
// it can read as the version of another page, hashed 2^32 hashes after it,
// which is why a version is kept with its page (purr_rows_same mixes both).
// Like the lines, none of it is part of a world's state.

extern uint64_t purr_page_versions; // Hashes made so far: the last one's number

// A page's version: only of one whose hash is of what it holds (`hashed` isn't UINT32_MAX)
static inline uint64_t purr_page_version(const purr_page *p)
{
    const uint64_t now = __atomic_load_n(&purr_page_versions, __ATOMIC_RELAXED);
    return now - (uint32_t)((uint32_t)now - p->version);
}

// The lines bytes `from` to `from + bytes` of a page of `size` bytes are in
static inline uint64_t purr_page_lines(const uint32_t size, const uint32_t from, const uint32_t bytes)
{
    if (size < 64u || (size & (size - 1u)) || !bytes || from >= size) return bytes ? PURR_PAGE_ALL_LINES : 0u;
    const uint32_t shift = (uint32_t)__builtin_ctz(size) - 6u;
    const uint32_t last = (bytes > size - from ? size - 1u : from + bytes - 1u) >> shift, first = from >> shift;
    const uint64_t to_last = last == 63u ? PURR_PAGE_ALL_LINES : (UINT64_C(1) << (last + 1u)) - 1u;
    return to_last & ~((UINT64_C(1) << first) - 1u);
}

// Lines of it are about to be written, maybe by several threads at once (a
// heap's runs): its hash is out of date
static inline void purr_page_wrote_lines(purr_page *p, const uint64_t lines)
{
    if ((__atomic_load_n(&p->written, __ATOMIC_RELAXED) & lines) != lines) __atomic_fetch_or(&p->written, lines, __ATOMIC_RELAXED);
    __atomic_store_n(&p->hashed, UINT32_MAX, __ATOMIC_RELAXED);
}

// ...bytes `from` to `from + bytes` of it
static inline void purr_page_wrote(purr_page *p, const uint32_t from, const uint32_t bytes)
{
    purr_page_wrote_lines(p, purr_page_lines(p->size, from, bytes));
}

// ...any of it
static inline void purr_page_dirty(purr_page *p)
{
    purr_page_wrote_lines(p, PURR_PAGE_ALL_LINES);
}

// Whether the bytes of `p` in `lines`, its hash being of what it holds now
// (purr_page_hash was asked for it since it was last written), are the bytes
// it held when it hashed to `kept`: it does now, or did just before, and none
// of those lines was written in between. False where nothing says. And the
// same of bytes `from` to `from + bytes`.
static inline bool purr_page_lines_same_since(const purr_page *p, const uint64_t kept, const uint64_t lines)
{
    if (__atomic_load_n(&p->hashed, __ATOMIC_ACQUIRE) == UINT32_MAX) return false;
    if (__atomic_load_n(&p->hash, __ATOMIC_RELAXED) == kept) return true;
    return __atomic_load_n(&p->before, __ATOMIC_RELAXED) == kept && !(__atomic_load_n(&p->wrote, __ATOMIC_RELAXED) & lines);
}

static inline bool purr_page_same_since(const purr_page *p, const uint64_t kept, const uint32_t from, const uint32_t bytes)
{
    return purr_page_lines_same_since(p, kept, purr_page_lines(p->size, from, bytes));
}

// Ends the program, saying it ran out of memory. Worlds grow as they need, so
// running out of memory is the only way they can't, and it can't happen the
// same way on every machine.
_Noreturn void purr_out_of_memory(void);

// Running out of memory (engine/src/memory.c). Where the system has none for a
// moment (Windows growing its page file, another program about to let go), an
// allocation waits for it, and the program stutters rather than ends:
//
//     uint32_t waited = 0;
//     while (!(p = malloc(bytes))) if (!purr_memory_wait(bytes, &waited)) purr_memory_ran_out(what, waited);
//     purr_memory_waited(bytes, waited);
//
// purr_alloc and its kin, and the scratch area, do. purr_memory_wait first lets
// go of what this thread keeps for later (its scratch spare), then sleeps a
// little longer each time it's asked, `waited` being how long it has so far in
// milliseconds (0 to start), and says false once that's 10 s, or at once on
// the web, where a page's memory has a most and its thread can't wait.
// purr_memory_waited says on stderr, once a second at most, that memory came
// after a wait. purr_memory_ran_out lets go of memory kept from the start for
// it, says on stderr that `what` couldn't be had (after the wait), how much
// memory this program and the system have, and whether the system as a whole
// is out, and ends the program.
bool purr_memory_wait(uint64_t bytes, uint32_t *waited_ms);
void purr_memory_waited(uint64_t bytes, uint32_t waited_ms);
_Noreturn void purr_memory_ran_out(const char *what, uint32_t waited_ms);
// Lets go of the memory kept for when it runs out (8 MiB, kept from the
// start; none on the web), once: purr_memory_ran_out does, and so does a
// crash's handler on Windows, for its dump and its stack.
void purr_memory_spend_reserve(void);

// How much memory this program and the system have, as text for a person
// ("this program has 6.9 GB (4.9 GB of it in RAM); all programs have ..."), in
// `text` of `size` bytes: its length. It allocates nothing and formats its own
// text, so a crash's handler can call it (on Linux, inside a signal).
size_t purr_memory_figures(char *text, size_t size);
// This program's own, in bytes, as those figures have it; 0 where it can't be told
uint64_t purr_memory_program(void);

// ---------------------------------------------------------------------------
// What a world another machine sent may take
//
// A few bytes can stand for much memory (a page of zeros is a byte or two of
// a delta), and an allocation that finds none ends the program. So a session
// that loads a world somebody sent it says first how much that may take
// (purr_budget_use), and what reads the world asks before it makes anything
// whose size those bytes decide (purr_budget_take), and fails as it does for
// bytes that aren't a world where there's no more. Pages shared with a base
// take none. It's the thread's own, and with none in use (a save, a replay, a
// tick) every asking is granted.

// The most one world may take on this machine: half its RAM, or 2 GiB where
// that isn't known; 1 GiB at the most on the web and in a 32-bit program,
// which can't have much more in all.
uint64_t purr_memory_world_most(void);
// ...another number, for tests; 0 for the machine's again.
void purr_memory_set_world_most(uint64_t bytes);
typedef struct purr_budget {
    uint64_t left;
    bool refused; // An asking was: all are from then on
} purr_budget;
// The thread's askings go by `budget` from here, until another is in use: NULL for none, which grants every one. Gives
// what was in use before. The session's reading of a world and the game's take from one budget, though the game may
// be in a library of its own, with a copy of the engine of its own (purr/engine.h).
purr_budget *purr_budget_use(purr_budget *budget);
// Whether `bytes` more may be made.
bool purr_budget_take(uint64_t bytes);

// Whether this is a run nobody watches: PURR_HIDDEN is set in the environment
// to anything but nothing or 0, as in the shell of an automated run or a build
// server, which mustn't put anything on somebody's screen, or wait for
// somebody. A dedicated server, which runs until it's stopped, is refused
// then unless its frames are counted (--frames). A program that stops shows
// no dialog, whether it stopped as above or crashed: on Windows, the C
// runtime's (a debug build's abort() shows one that waits for a click) and
// the system's are off from the program's start, so what it said on stderr
// is all there is.
bool purr_hidden(void);

// malloc, calloc and realloc (which takes the old block's size), for memory
// code on several threads uses: running out ends the program. On the web,
// they make sure this thread can use the memory they give (purr_memory_sync)
// before anything touches it, which calloc and realloc can't.
void *purr_alloc(size_t size);
void *purr_alloc_zeroed(size_t count, size_t size);
void *purr_realloc(void *p, size_t old_size, size_t size);

// On the web with threads: when another thread grew the program's memory, V8
// (Node 24's, at least) lets this one use what was added only once it hears
// of it, which can come after it got memory there from malloc or from another
// thread. memcpy and memset into it trap until then. This brings it up to
// date, and costs a comparison when it is. Code that picks up what other
// threads made calls it first (purr/jobs.h's tasks and the systems' ends).
#if defined(__wasm__) && defined(__wasm_atomics__)
void purr_memory_sync(void);
#else
static inline void purr_memory_sync(void)
{
}
#endif

// Whether two runs of bytes are the same: what memcmp says of them, for the
// runs a tick compares whole (a page against the one a snapshot shares, a
// list's chunk against what C gave for it). The web's C library compares a
// byte at a time, which a tick that compares megabytes can't afford, so there
// it's 64 bytes at a time.
#ifdef __wasm__
bool purr_same_bytes(const void *a, const void *b, size_t size);
#else
static inline bool purr_same_bytes(const void *a, const void *b, const size_t size)
{
    return memcmp(a, b, size) == 0;
}
#endif

// A page of `size` bytes, zeroed, with one reference.
purr_page *purr_page_new(uint32_t size);
// A page of `size` bytes with one reference and an initialized header, whose
// payload bytes are left uninitialized for callers that overwrite them.
purr_page *purr_page_new_unzeroed(uint32_t size);

static inline void *purr_page_data(const purr_page *p)
{
    return (void *)(uintptr_t)(p + 1);
}

// A page's references are counted atomically: a world can be let go of on another thread (a server's kept tick's,
// on the pool's background threads) while the worlds sharing its pages are copied, written and let go of. Whoever
// sees as many references as it holds has the page alone, and nobody else can change that until it shares it again.
static inline uint32_t purr_page_refs(const purr_page *p)
{
    return __atomic_load_n(&p->refs, __ATOMIC_ACQUIRE);
}

static inline void purr_page_retain(purr_page *p)
{
    __atomic_add_fetch(&p->refs, 1u, __ATOMIC_RELAXED);
}

// Retains one reference while the page stays below saturation (UINT32_MAX - 1),
// returning false instead of wrapping. Lock-free CAS for index sites holding pages.
static inline bool purr_page_try_retain(purr_page *p)
{
    uint32_t r = __atomic_load_n(&p->refs, __ATOMIC_RELAXED);
    while (r < UINT32_MAX - 1u) {
        if (__atomic_compare_exchange_n(&p->refs, &r, r + 1u, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) return true;
    }
    return false;
}

// `refs` more references to it, as a world or a delta shares it.
static inline void purr_page_retain_more(purr_page *p, const uint32_t refs)
{
    __atomic_add_fetch(&p->refs, refs, __ATOMIC_RELAXED);
}

// Lets go of a page nothing refers to: it's kept for the next page of its
// size, this thread's or another's, or freed when enough are kept.
void purr_page_give(purr_page *p);

// Lets go of `refs` references; the last one lets go of the page
// (purr_page_give). NULL does nothing.
// A holder releasing its own references does so exclusively (a world is only
// written or freed on one thread). Seeing refs == `refs` with acquire therefore
// means every other holder has already finished its release and synchronized
// with this load, so no other thread can reach `p` to retain or release it;
// we can drop it straight to the spare pool without an atomic RMW.
static inline void purr_page_release(purr_page *p, const uint32_t refs)
{
    if (!p) return;
    if (__atomic_load_n(&p->refs, __ATOMIC_ACQUIRE) == refs) {
        __atomic_store_n(&p->refs, 0u, __ATOMIC_RELAXED);
        purr_page_give(p);
        return;
    }
    if (__builtin_expect(__atomic_sub_fetch(&p->refs, refs, __ATOMIC_ACQ_REL) == 0u, 0)) purr_page_give(p);
}

// Lets go of one reference to each of `count` pages (NULLs skipped), reaching this thread's spare pool once.
void purr_page_release_many(purr_page *const *pages, uint32_t count);

// Memory for a page of `size` bytes, with whatever was there in it, header
// and all: for a page whose every byte is about to be set. It's one that was
// let go of, when there's one of that size, which costs no call and is still
// in the CPU's caches; else it's new.
purr_page *purr_page_take(uint32_t size);

#ifdef PURR_PAGE_STATS
// For measuring, in a build of everything that says PURR_PAGE_STATS: since the program started, on every thread,
// the pages taken (purr_page_take: a new page, a copy, or one written apart from a shared one) and their bytes,
// then those of them that were copies of a page another holder shares (purr_page_copy, purr_page_own_copy_around)
// and theirs. bench/bench.c prints them for the server and the clients.
extern uint64_t purr_page_stats[4];
#endif

// Frees the pages kept to hand out again, this thread's and the ones threads
// share. For hot reloading, before a game's library is unloaded (purr/host.h).
void purr_pages_free(void);

// A copy of shared `p` to change, for purr_page_own.
purr_page *purr_page_own_copy(purr_page *p, uint32_t mine, uint32_t keep);

// The same, for whoever is about to write over all of the `bytes` from `from`
// on: those aren't copied, and are whatever was in memory until they're
// written.
purr_page *purr_page_own_copy_around(purr_page *p, uint32_t mine, uint32_t keep, uint32_t from, uint32_t bytes);

// `p` to change, through `mine` of its references: itself when nobody else
// has it, or else a copy of its first `keep` bytes (the rest zero), which
// takes those references over. Its hash is out of date either way, and any of
// it may be written (purr_page_dirty).
static inline purr_page *purr_page_own(purr_page *p, const uint32_t mine, const uint32_t keep)
{
    purr_page *own = purr_page_refs(p) != mine ? purr_page_own_copy(p, mine, keep) : p;
    purr_page_dirty(own);
    return own;
}

// ...where only bytes `from` to `from + bytes` of it will be written (Lines
// written, above).
static inline purr_page *purr_page_own_for(purr_page *p, const uint32_t mine, const uint32_t keep, const uint32_t from,
                                           const uint32_t bytes)
{
    purr_page *own = purr_page_refs(p) != mine ? purr_page_own_copy(p, mine, keep) : p;
    purr_page_wrote(own, from, bytes);
    return own;
}

// A copy of `p`'s first `keep` bytes (the rest zero), with `refs` references
// and its hash out of date: as `p` but where it's zeros (Lines written).
// `p` keeps its own.
purr_page *purr_page_copy(const purr_page *p, uint32_t refs, uint32_t keep);

// A page taken (purr_page_take) whose bytes are about to be set some other
// way than by a copy: its header, with all of it written.
static inline void purr_page_start(purr_page *p, const uint32_t refs, const uint32_t size, const uint32_t first, const uint64_t was)
{
    *p = (purr_page){.refs = refs, .size = size, .first = first, .hashed = UINT32_MAX, .was = was, .written = PURR_PAGE_ALL_LINES};
}

// The hash of its first `bytes` bytes, kept until it changes.
uint64_t purr_page_hash(purr_page *p, uint32_t bytes);

// The pages a hash is about to ask of whose own hash isn't of what they hold
// now, gathered so that they're hashed on several threads before it asks
// (purr/jobs.h): the hash then finds each one's kept, and comes out as it
// would have. A page is a piece of work of its own, whichever thread takes
// it, so a world that changed in megabytes is hashed by as many threads as
// come. A zeroed one is ready to use.
typedef struct purr_stale_page {
    purr_page *page;
    uint32_t bytes; // Of it that are in use: what its hash covers
} purr_stale_page;

typedef struct purr_stale_pages {
    purr_stale_page *pages;
    uint32_t count;
    uint32_t room;
    uint64_t bytes; // To hash, in all
} purr_stale_pages;

// `p` joins them, if its hash isn't of its first `bytes` bytes as they are.
// Each page once: a world has no page twice among what it hashes.
void purr_page_stale(purr_stale_pages *s, purr_page *p, uint32_t bytes);

// Hashes them on `jobs`' threads, where there's enough for that to pay, and
// lets the list go: it's zeroed. With less, or no threads (NULL), nothing is
// hashed here, and the hash that follows does it as it asks. Never from
// inside a tick, or anything else those threads are running. Returns how
// many pages it hashed, for whoever measures or tests it: 0 when it left
// them to the hash that follows.
struct purr_jobs;
uint32_t purr_pages_hash(purr_stale_pages *s, const struct purr_jobs *jobs);
