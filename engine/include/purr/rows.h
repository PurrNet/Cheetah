#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/entity.h"
#include "purr/table.h"

// What a system written in C is handed (`extern system Move(mut Position
// position, Velocity velocity, Time time);`): a run of rows, the entities it
// runs for that are side by side in the match's memory, and their components
// as arrays.
//
//     void Move(purr_rows *rows, const Time *time)
//     {
//         const uint32_t count = purr_rows_count(rows);
//         float *x = purr_rows_floats_mut(rows, 0, offsetof(Position, x));
//         const float *dx = purr_rows_floats(rows, 1, offsetof(Velocity, x));
//         for (uint32_t i = 0; i < count; i++) x[i] += dx[i] * time->dt;
//     }
//
// The function is called once for each run: a chunk of an archetype the
// system's filters admit, or a piece of one when the tick shares a chunk out
// over threads, in the order a system written in Purr would go through them
// on one thread. A system that runs once a tick (no component, no filter) is
// called once, with no rows. The singletons the system takes follow `rows`,
// each a pointer, in the declaration's order.
//
// A component is kept in lanes: a column of 4 bytes of it each, so a field of
// 4 bytes (a float, an int, an int enum) is an array of its own, a value a
// row. Components are numbered from 0, in the order of the system's
// parameters (filters don't count), and a field is named by where it starts
// in the C struct that has the component's fields in order
// (offsetof(Position, x)): Purr's types have no padding but what they write
// out, so the two layouts match.
//
// Nothing is copied to read. An array to write is asked for by itself, one
// field at a time, and only then does that lane's memory become the match's
// to change: the match shares what it doesn't change with its snapshots (see
// purr/page.h), and a client keeps one of every tick. A lane that comes out
// as it was is shared again once the function returns, so asking for an array
// and writing nothing new into it leaves the match as it was.
//
// An array to write has what's there in it, and is the field from then on: C
// reads it through that pointer too. An array of the same field that was asked
// for to read before it may no longer be the one the run writes. Every array
// is the run's: good until the function returns, and no longer.
//
// A system that says `[ByChunk]` is asked first which rows it has anything to
// do for, a whole chunk at a time, and is then handed only those (below, By
// chunk).
//
// What C does with the rows has to come out the same on every machine and on
// any number of threads, as everything C does (see purr/jobs.h): a run only
// reaches its own rows, and a system that keeps state between runs takes a
// `mut` singleton, which keeps it on one thread. C can't spawn, destroy, add
// or remove components or send events from here.
//
// A call that can't be answered stops the program, saying what to write
// instead: a component the system doesn't take, an offset that isn't a 4-byte
// field's, an array to write of a component that isn't `mut`.

// One of the system's component parameters in an archetype: generated code's.
typedef struct purr_rows_component {
    uint32_t column; // Its first lane's column in the archetype's table
    uint32_t size;   // Its bytes: its lanes are purr_lane_width(size) bytes each
    int32_t held;    // `mut`: where its lanes start in purr_rows.held; -1 for one the system only reads
} purr_rows_component;

// Internal tick completion, one slot per once-per-tick C system. Slots run in
// declaration order after all queued changes, on the tick's calling thread.
typedef struct purr_tick_completion {
    void (*finish)(void *context, const purr_entities *entities);
    void *context;
} purr_tick_completion;

// A run of rows. C reads it through the functions below.
typedef struct purr_rows {
    purr_table *table;
    const purr_columns *columns;
    const purr_rows_component *components;
    // For each lane the system can change: the page a snapshot shares, once
    // the run took one of the table's own to write (purr_rows_end puts it
    // back if nothing changed); else NULL
    purr_page **held;
    const char *system; // Its name in Purr, for messages
    uint32_t component_count;
    uint32_t chunk;
    uint32_t first; // Its first row in the chunk
    uint32_t count;
    bool whole;     // It has the chunk to itself: no other thread has a piece of it
    const purr_entities *entities; // Read-only identity and Snap metadata, for this call only
    purr_tick_completion *completion; // Internal; NULL for entity runs
    bool took; // A lane took a page: `held` is NULL or a page for every lane from then on, and nothing before
    // A system that's asked by chunk (below, By chunk); NULL and 0 for any other, but its archetype
    uint32_t archetype;       // The rows', as purr_entity_location says it; PURR_ARCHETYPE_NONE for any other
    uint64_t *due;            // While it's asked what a chunk has for it: a bit a row, 1 for one it's to be handed
    const uint64_t *admitted; // ...and a bit a row, 1 for one of the system's own; NULL where all of the chunk's are
    uint64_t admitted_as;     // A number of which rows those are: 0 where all of them are
    struct purr_rows_walk *walk;
} purr_rows;

// Internal physics-history hook. The context must remain valid through tick
// completion; retained row/lane pointers are never valid. C may only finalize
// state covered by its system's declared mutable singleton access.
void purr_rows_after_tick(purr_rows *rows, void (*finish)(void *, const purr_entities *), void *context);
void purr_rows_finish_tick(purr_tick_completion *completions, uint32_t count, const purr_entities *entities);

// How many rows the run has: every array has that many values. 0 for a system
// that runs once a tick.
static inline uint32_t purr_rows_count(const purr_rows *rows)
{
    return rows->count;
}

// What an entity is to the game's developer: the game's own components of its archetype ("Crate, Health"), without the
// packages' and Transform. "" where it has none, and in a build with its names stripped. Generated with every program
// that has a system written in C or a parent, for what a package or a SetParent says of an entity (purr_debug_error_once).
const char *purr_archetype_words(uint32_t archetype);

static inline const char *purr_entity_words(const purr_entities *entities, const purr_entity e)
{
    return entities ? purr_archetype_words(purr_entity_location(entities, e).archetype) : "";
}

// Each row's entity: NULL for a run of no rows.
const purr_entity *purr_rows_entities(const purr_rows *rows);

// The array of a 4-byte field of component `component`, a value a row:
// `offset` is where the field starts in the component (offsetof). To read.
const float *purr_rows_floats(const purr_rows *rows, uint32_t component, size_t offset);
const int32_t *purr_rows_ints(const purr_rows *rows, uint32_t component, size_t offset);

// The same to write, for a component the system takes as `mut`, with what's
// there in it.
float *purr_rows_floats_mut(purr_rows *rows, uint32_t component, size_t offset);
int32_t *purr_rows_ints_mut(purr_rows *rows, uint32_t component, size_t offset);

// For a package's own C, which is built with the engine and goes through every lane of runs a few rows long, where the
// calls above are most of what it costs: the pages of component `component`'s lanes, one after another, with nothing
// checked. The run's rows are in each from row `rows->first` on (purr_page_data).
static inline purr_page **purr_rows_pages(const purr_rows *rows, const uint32_t component)
{
    return &rows->table->pages[rows->chunk * rows->columns->count + rows->components[component].column];
}

// Whether the run can write one of them where it is, as no snapshot shares it: what it hashed to is then out of date.
// Where it can't, purr_rows_ints_mut takes the run a page of its own.
static inline bool purr_rows_page_own(purr_page *page)
{
    if (purr_page_refs(page) != 1u) return false;
    if (page->hashed != UINT32_MAX) page->hashed = UINT32_MAX;
    return true;
}

// One row's whole component, into `value` and from it: for fields that aren't
// 4 bytes (a long is two lanes and an entity four, a bool a byte of one), for a
// component whose size isn't a multiple of 4, and for C that works a struct at
// a time. purr_rows_set writes the lanes that differ from what's there, so
// putting back what was read costs nothing.
//
// `value` is as large as the component: one that a field was added to copies past the end of a struct that wasn't given it.
// A build with assertions stops over that, where the compiler knows how large what `value` points to is.
void purr_rows_get(const purr_rows *rows, uint32_t component, uint32_t row, void *value);
void purr_rows_set(purr_rows *rows, uint32_t component, uint32_t row, const void *value);

// Stops over a component larger than the `room` its row is copied into or from (SIZE_MAX: the compiler can't tell)
void purr_rows_fits(const purr_rows *rows, const char *function, uint32_t component, size_t room);

#ifndef NDEBUG
static inline void purr_rows_get_fitting(const purr_rows *rows, const uint32_t component, const uint32_t row, void *value, const size_t room)
{
    purr_rows_fits(rows, "purr_rows_get", component, room);
    purr_rows_get(rows, component, row, value);
}

static inline void purr_rows_set_fitting(purr_rows *rows, const uint32_t component, const uint32_t row, const void *value, const size_t room)
{
    purr_rows_fits(rows, "purr_rows_set", component, room);
    purr_rows_set(rows, component, row, value);
}

#define purr_rows_get(rows, component, row, value) purr_rows_get_fitting(rows, component, row, value, __builtin_object_size(value, 0))
#define purr_rows_set(rows, component, row, value) purr_rows_set_fitting(rows, component, row, value, __builtin_object_size(value, 0))
#endif

// ---------------------------------------------------------------------------
// Rows nothing wrote
//
// A system that looks at every row every tick, and in most ticks finds
// nothing to do for most of them, can keep that it found nothing and leave
// the run alone while its rows are as they were, without reading them:
//
//     uint64_t content = SEED, version = SEED;
//     if (purr_rows_same(rows, 0, 0, sizeof(Body), &content, &version) && seen(content)) return;
//
// purr_rows_same takes the fields of component `component` from `offset` on,
// `bytes` of them (4-byte fields, as the arrays are; a long is two), or the
// rows' entities for PURR_ROWS_ENTITIES (`offset` and `bytes` 0), and mixes
// two numbers of the chunk's rows of them into the two it's given, each
// carried on from the call before:
//
// - `content`: what they hold. The same bytes give the same number, in any
//   tick, world or snapshot of this process, so it's what to keep by when what
//   the system does with the rows follows from the rows alone.
// - `version`: which writing of them this is (purr/page.h, Versions). It's
//   the same only while nothing has written them, and never again after, on
//   this world or another, so it's what to keep by when what the system does
//   also rests on something that isn't in the rows: as long as the system
//   says so whenever that changes for a run's rows (purr_rows_touch).
//
// It says false, the numbers left as they were, when nothing can be said: one
// of them was written since the world was last hashed (a world is hashed
// after every tick of a match, so that's a row written in this tick, or a
// world nothing hashes). Then the system does its work, as it does for a
// number it hasn't seen.
//
// Both numbers are of the whole chunk's rows of those fields, which is more
// than the run's where it's a piece of one: mix in where the run starts and
// how many rows it has (rows->first, purr_rows_count). They're this
// process's: never part of the match, never sent, never compared with
// another machine's, and what a system keeps by them is its own memory,
// outside the match. So skipping a run has to leave the match exactly as
// running it would have: only work that would have found nothing to do is
// left out.
#define PURR_ROWS_ENTITIES UINT32_MAX
bool purr_rows_same(const purr_rows *rows, uint32_t component, size_t offset, size_t bytes, uint64_t *content, uint64_t *version);

// A field that is a list (`List<float2> points`) holds where the list is, and
// its elements are in the world's heap: code that sets an element writes the
// heap and leaves the row as it was, so purr_rows_same of the field says
// which list each row has and nothing of what the lists hold. This says the
// rest for a version: which writing each page is that the run's rows' lists
// are in (a list's block, and its chunks where it has them), mixed into
// `version` in the rows' order. The same number with the same version of the
// field itself: no element of any of the run's lists was written since.
//
// It says false, the number left as it was, where nothing can be said: a page
// written since the world was last hashed, or a list that isn't the world's.
// An empty list and one of the asset pack's have nothing that can be written
// and add nothing. It reads each row's field, so it costs a couple of loads a
// row where purr_rows_same costs a few a run; a page is another version when
// anything in it was written, another list's elements too, so a run may be
// found written whose own lists weren't. `offset` is of the list field
// (offsetof(its struct, points)).
bool purr_rows_lists_same(const purr_rows *rows, uint32_t component, size_t offset, uint64_t *version);
// ...and of one list, wherever it's kept (a singleton's, a map's entries)
struct purr_list;
bool purr_rows_list_same(struct purr_list list, uint64_t *version);

// The field of a `mut` component counts as written, though no byte of it
// changes: its rows are another version from here on (purr_rows_same says
// false of them until the world is hashed again, and another version after),
// in this world and every one made from it, and no snapshot from before has
// them at it. For a system that keeps something by a version: when it changes
// the other state its work rests on, for rows of this run, it touches a field
// it keeps by, so nothing it kept before the change is found again by rows
// from before it. A run that has the chunk to itself only (rows->whole).
void purr_rows_touch(purr_rows *rows, uint32_t component, size_t offset);

// The same for what a system looks at every tick that isn't a run's rows: the
// entity table's slots (rows->entities->page), and a singleton's list of
// records. Each mixes into `version` which writing a page is, as
// purr_rows_same mixes its rows' pages: the same number only while nothing has
// written the page, on this world or any other. Each says false, the number
// left as it was, where nothing can be said.
//
// - purr_rows_page_same: of `page`. False for one written since it was last
//   hashed.
// - purr_rows_list_run_same: of the page the elements of `run` are in, the
//   run a cache holds of a world's list (purr_list_cached_at filled it, and
//   nothing has moved the list's heap since), with where in the page they
//   start. So what was found of elements `run->first` to `run->first +
//   run->count`, or of some of them, is found again by the same number. False
//   too for a cache with no run, and for an asset's list.
//
// A heap's page holds other blocks than the list's where the list is small
// (purr/heap.h), so its run may be found written when another list was; a
// list in chunks has a page to each chunk.
struct purr_list_cache;
bool purr_rows_page_same(const purr_page *page, uint64_t *version);
bool purr_rows_list_run_same(const struct purr_list_cache *run, uint64_t *version);

// ---------------------------------------------------------------------------
// By chunk
//
//     [ByChunk] extern system Move(mut Body body, mut Physics physics);
//
// A system goes through its entities in their order, and a run of rows is as
// long as entities that follow one another in it are side by side in memory.
// In a level spawned by one loop that's all of them; in a scene, where each
// object's place in the order is its own and objects of several archetypes are
// mixed, it's one or two. So a system that finds most of its rows with nothing
// to do can't afford to be called for each run to say so: with `[ByChunk]` its
// C is called twice over, and the first time is by what the rows are kept in.
//
// 1. Asked (purr_rows_asked says true): once for each chunk, whole, from its
//    first row, in no order that means anything. C marks the rows it has
//    something to do for (purr_rows_due), and leaves the rest: a chunk
//    nothing wrote is left at the cost of purr_rows_same.
// 2. Handed: the marked rows, and no others, in the entities' order, in runs
//    of rows that follow one another, as any system's. Where no row was
//    marked there's no second time.
//
// So a row that isn't marked has to be one the system would have gone through
// and changed nothing for, whatever the rows before it in the order did. Where
// what a row did can give others something to do, C says so as it does it
// (purr_rows_ask_again): every chunk is asked for again, and the rows marked
// then are handed out if they come after the run at hand.
//
// A chunk can have rows that aren't the system's: one whose entity left (its
// entity is the null one), or one its filters leave out. purr_rows_has says
// which are: a mark on another is nothing. `admitted_as` is a number of which
// they are, for one a chunk is kept by. What's said above of a run's arrays,
// and of what it can write, is so of a chunk's too, so a system that doesn't
// mind the order does all its work when it's asked and marks nothing.
static inline bool purr_rows_asked(const purr_rows *rows)
{
    return rows->due != NULL;
}

static inline bool purr_rows_has(const purr_rows *rows, const uint32_t row)
{
    return !rows->admitted || (rows->admitted[row >> 6] >> (row & 63u) & 1u) != 0;
}

static inline void purr_rows_due(purr_rows *rows, const uint32_t row)
{
    rows->due[row >> 6] |= UINT64_C(1) << (row & 63u);
}

void purr_rows_all_due(purr_rows *rows);
void purr_rows_ask_again(purr_rows *rows);

// ---------------------------------------------------------------------------
// The same rows, later in the tick
//
// A system that learns something from a run's rows for a later system of the
// same tick to act on can't tell from a version that the rows are still as
// it read them when the later one runs: a system between the two may have
// written them, and rows written in this tick have no version until the
// world is hashed. A mark is of the fields purr_rows_same names, as they are
// when it's taken, to ask about until the tick ends:
//
//     purr_rows_mark mark;
//     if (purr_rows_mark_of(rows, 0, offsetof(Body, id), sizeof(int64_t), &mark)) remember(mark);
//     ...and from the later system's C:
//     if (purr_rows_mark_holds(&mark)) ...nothing has written them since
//
// purr_rows_mark_of says false where purr_rows_same does: nothing can be said
// of rows written since the world was last hashed, and no mark is made.
// purr_rows_mark_holds says whether the chunk's rows of those fields are the
// writing the mark was taken of: false once anything wrote one of them (even
// what it held, where that made the page the table's own), or the table let
// the chunk go. Like the numbers, a mark is of the whole chunk and is this
// process's own.
//
// It's good in the tick it was taken in, on the world it was taken on, and
// no longer. It names the world's table, which lasts as long as its world.
// And it doesn't say which rows the chunk has: an entity that comes to a
// chunk writes its row, but one that leaves writes the entities at the most,
// and the last row's leaving writes nothing (the count says it). Structural
// changes wait for the end of the tick, so within one the rows are the same.
typedef struct purr_rows_mark {
    const purr_table *table;
    uint32_t chunk, columns; // Its chunk, and the columns a chunk of the table has
    uint32_t first, lanes;   // The columns it's of
    uint64_t version;        // Which writing of them it's of
} purr_rows_mark;
bool purr_rows_mark_of(const purr_rows *rows, uint32_t component, size_t offset, size_t bytes, purr_rows_mark *mark);
bool purr_rows_mark_holds(const purr_rows_mark *mark);

// For generated code, around the call into C: rows `first` to `first + count`
// of `chunk`, with room in `held` for a page a lane of each `mut` component.
// `whole` says the run has the chunk to itself; the pieces of a chunk that's
// shared out find the pages they write the table's own already (a system's
// `own`, purr/jobs.h). A NULL table is a run of no rows.
void purr_rows_begin(purr_rows *rows, purr_table *table, const purr_columns *columns, uint32_t chunk, uint32_t first, uint32_t count,
                     bool whole, const purr_rows_component *components, uint32_t component_count, purr_page **held,
                     const char *system);
void purr_rows_end(purr_rows *rows);

// A sparse presence filter for extern systems: column is the sparse presence column (or UINT16_MAX if not stored).
typedef struct purr_rows_sparse {
    uint16_t column;
    uint8_t need; // 0 = without (pres[i] == 0), 1 = with (pres[i] != 0)
} purr_rows_sparse;

// Next contiguous run [*run_from, *run_to) of rows in [*scan, to) matching all sparse filters.
bool purr_rows_span_next(const purr_table *table, const purr_columns *columns, uint32_t chunk,
                         const purr_rows_sparse *filters, uint32_t filter_count,
                         uint32_t *scan, uint32_t to, uint32_t *run_from, uint32_t *run_to);

// ...and around one that's asked by chunk: the archetypes it runs on, their numbers ascending, and then
//
//     purr_rows_walk_begin(&walk, ...);
//     while (purr_rows_walk_next(&walk, &rows)) Move(&rows, &w->Physics);
//
// purr_rows_walk_next ends the call before, and its last, which says false, what the walk took.
typedef struct purr_rows_sparse_slice {
    uint32_t offset;
    uint32_t count;
} purr_rows_sparse_slice;

typedef struct purr_rows_place {
    uint32_t archetype;
    uint32_t table; // Where the archetype's table is in the world, in bytes
    const purr_columns *columns;
    const purr_rows_component *components;
    // Sets the bit of each of a chunk's `count` rows that's the system's, where a filter leaves some out; NULL where none does
    void (*admits)(const void *world, uint32_t chunk, uint32_t count, uint64_t *rows);
} purr_rows_place;

typedef struct purr_rows_due_row {
    purr_entity key;
    uint32_t place, row; // The row in its table
} purr_rows_due_row;

// A place that has rows, and where its bits start
typedef struct purr_rows_used {
    uint32_t place, first;
} purr_rows_used;

typedef struct purr_rows_walk {
    void *world;
    const purr_entities *entities;
    const purr_rows_place *places;
    const purr_rows_sparse *filters;
    const purr_rows_sparse_slice *filter_slices;
    const char *system;
    purr_page **held;
    uint32_t place_count, component_count;
    uint64_t mark;       // This thread's scratch area as the walk began: all of what follows is there
    uint64_t *bits;      // The rows to hand out: a bit each, a chunk's words after another's
    uint64_t *admitted;  // Room for a chunk's own
    purr_rows_used *used;
    uint32_t used_count, words;
    uint64_t rows;       // How many rows the places' tables have
    uint32_t next, chunk; // While it asks: the next chunk, of the next of the places used
    bool asking, again, after, called;
    purr_entity last;    // `after`: the entity up to which rows were handed out before the chunks were asked for again
    // The rows to hand out, sorted, where they're few, and the spans of all the places' rows where they aren't
    purr_rows_due_row *few;
    uint32_t few_count, at;
    const purr_entity_span *spans;
    uint32_t span_count, in_span; // ...and how far in the span at hand
} purr_rows_walk;
void purr_rows_walk_begin(purr_rows_walk *walk, void *world, const purr_entities *entities, const purr_rows_place *places,
                          uint32_t place_count, uint32_t component_count, purr_page **held, const char *system);
void purr_rows_walk_begin_filtered(purr_rows_walk *walk, void *world, const purr_entities *entities, const purr_rows_place *places,
                                   uint32_t place_count, uint32_t component_count, purr_page **held, const char *system,
                                   const purr_rows_sparse *filters, const purr_rows_sparse_slice *filter_slices);
bool purr_rows_walk_next(purr_rows_walk *walk, purr_rows *rows);
