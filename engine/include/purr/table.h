#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "purr/entity.h"
#include "purr/net.h"
#include "purr/page.h"

// Archetype storage and the queue of structural changes, as worlds keep them.
// Generated code calls these with each archetype's purr_columns.
//
// A table holds the entities with one combination of components, as columns:
// the entities themselves, the scene each is in (in a world with scenes),
// then each component. Its rows are in chunks of 1 << shift, and a chunk's
// rows of one column are one page, which the world's snapshots share until
// one of them changes it (see purr/page.h): changing a column of a chunk
// copies that page alone. The first chunk starts small and grows, so an
// archetype with a few entities takes little memory. Tables grow with no limit
// but memory.

typedef struct purr_columns {
    uint32_t count;        // Columns
    uint32_t shift;        // Each chunk has room for 1 << shift rows
    const uint32_t *sizes; // Each column's element size
} purr_columns;

typedef struct purr_table {
    uint32_t count;     // Rows in use
    uint32_t chunks;    // Chunks with pages: every one has a row in use
    uint32_t last_room; // Rows the last chunk has room for: only the first chunk, alone, has room for fewer than 1 << shift
    uint32_t room;      // Chunks `pages` has room for
    purr_page **pages;  // Chunk c's column k: pages[c * columns + k]
    // An archetype's table only (column 0 the entities): rows below `count`
    // whose entity left, the null entity in their entity cell and the rest as
    // it was. Filling one from the end, as a table without them would, writes
    // a row of every column of its chunk, which copies all of the chunk's
    // pages a snapshot shares; a hole writes one cell. An entity that comes
    // fills a hole of the last chunk, which an append would write anyway, or
    // else goes at the end; the last row's holes go with it, and the end of a
    // tick fills them from the end once they're a 32nd of the table
    // (purr_table_settle). Where they are is in the rows, so the same changes
    // leave the same holes on every machine, and these counts follow from the
    // rows (purr_table_count_holes).
    uint32_t holes;        // Rows that are holes
    uint32_t hole_from;    // No hole is below this row
    uint32_t *chunk_holes; // Each chunk's holes, `room` of them
} purr_table;

// Whether a row of an archetype's table is a hole: its entity is the null one.
static inline bool purr_row_gone(const purr_entity *e)
{
    return purr_entity_is_null(*e);
}

// Whether chunk `chunk` has no holes, so its rows from 0 to purr_table_rows are all entities.
static inline bool purr_table_whole(const purr_table *t, const uint32_t chunk)
{
    return !t->holes || !t->chunk_holes[chunk];
}

// The entities in the table: its rows but its holes.
static inline uint32_t purr_table_live(const purr_table *t)
{
    return t->count - t->holes;
}

// The next run of entities in a chunk's rows from *at up to `to`, given its
// entity column: *at moves past any holes to the run's first row, and the
// row after its last is returned (*at itself when there's none left).
static inline uint32_t purr_table_run(const purr_entity *entities, uint32_t *at, const uint32_t to)
{
    uint32_t from = *at;
    while (from < to && purr_row_gone(&entities[from])) from++;
    uint32_t end = from;
    while (end < to && !purr_row_gone(&entities[end])) end++;
    *at = from;
    return end;
}

// Rows in use in a chunk.
static inline uint32_t purr_table_rows(const purr_table *t, const uint32_t shift, const uint32_t chunk)
{
    const uint32_t left = t->count - (chunk << shift);
    return left < (1u << shift) ? left : 1u << shift;
}

// Whether any of a chunk's rows is marked, of a table's `rows` with a bit each in `marks` (which rows a system's guard
// lets through: a chunk with none is left as it is).
static inline bool purr_rows_marked(const uint64_t *marks, const uint32_t rows, const uint32_t shift, const uint32_t chunk)
{
    const uint32_t from = chunk << shift;
    if (from >= rows) return false;
    const uint32_t to = rows - from < (1u << shift) ? rows : from + (1u << shift);
    for (uint32_t row = from; row < to;) { // A word at a time where the chunk has all of it
        if ((row & 63u) == 0u && (to - row >= 64u || to == rows)) {
            if (marks[row >> 6]) return true;
            row += to - row < 64u ? to - row : 64u;
        } else {
            if (marks[row >> 6] >> (row & 63u) & 1u) return true;
            row++;
        }
    }
    return false;
}

// A chunk's rows of a column, to read.
static inline const void *purr_table_column(const purr_table *t, const purr_columns *c, const uint32_t chunk,
                                            const uint32_t column)
{
    return purr_page_data(t->pages[chunk * c->count + column]);
}

// A row's value in a column, to read.
static inline const void *purr_table_get(const purr_table *t, const purr_columns *c, const uint32_t row,
                                         const uint32_t column)
{
    const uint8_t *rows = purr_table_column(t, c, row >> c->shift, column);
    return rows + (size_t)(row & ((1u << c->shift) - 1u)) * c->sizes[column];
}

// A component in an archetype is in lanes: its bytes `width` at a time, each a
// column of its own, so a loop over a chunk's rows reads and writes each field
// side by side, as SIMD wants them. The width is 4 bytes, or 2 or 1 for a
// component whose size isn't a multiple of 4 (or 2). Generated code knows
// every component's lanes; this is what hosts and tools that read a world's
// bytes go by.
static inline uint32_t purr_lane_width(const uint32_t component_size)
{
    return component_size % 4u == 0 ? 4u : component_size % 2u == 0 ? 2u : 1u;
}

// A row's component, from its `lanes` columns of `width` bytes starting at
// column `first`, into `value`; and to change, from `value` into them, their
// pages made this table's own.
void purr_table_gather(const purr_table *t, const purr_columns *c, uint32_t row, uint32_t first, uint32_t lanes, uint32_t width,
                       void *value);
// The same from a chunk's lanes found once (purr_table_column of each, `lanes` of them from the component's first):
// `row` is the row's place in the chunk. For a loop over a chunk's rows that only reads them.
static inline void purr_lanes_gather(const uint8_t *const *lanes, const uint32_t row, const uint32_t count, const uint32_t width,
                                     void *value)
{
    uint8_t *out = value;
    for (uint32_t k = 0; k < count; k++) memcpy(out + (size_t)k * width, lanes[k] + (size_t)row * width, width);
}
void purr_table_scatter(purr_table *t, const purr_columns *c, uint32_t row, uint32_t first, uint32_t lanes, uint32_t width,
                        const void *value);
// Like purr_table_scatter, writing every lane unconditionally into an uninitialized
// row from purr_table_add_raw (skips comparing against zeros).
void purr_table_scatter_raw(purr_table *t, const purr_columns *c, uint32_t row, uint32_t first, uint32_t lanes, uint32_t width,
                            const void *value);
// Rows of a component of four-byte lanes into a chunk's lanes of it, whose pages are the table's own already: `n` rows from
// the chunk's `row` on, `size` bytes apart in `rows`, and of them the lanes in `some`, a bit each. A lane is written for
// all of the rows before the next one is: a wide component's written a row at a time goes to more places at once than a
// processor follows.
void purr_lanes_scatter_rows(uint8_t *const *restrict lanes, uint32_t row, const void *restrict rows, uint32_t n, uint32_t size, uint64_t some);

// A chunk's lanes of a component (columns `first` on, `lanes` of them), for a
// loop over its rows to change: where each lane's rows are read, into `in`,
// and where they're written, into `out`.
//
// With `apart`, which a loop that writes every row of the chunk can ask for,
// they're two places: each lane is read where it is and written into a page
// of its own, with nothing copied first, which is all a page a snapshot shares
// costs then. Without it they're one place: a page this table alone has, in
// place, or a copy of one its snapshots share.
//
// Either way a loop which changes nothing leaves the page as it was, shared
// and with its hash good: purr_table_lanes_end makes each page whose rows
// changed the table's, and lets the rest go. purr_table_lanes_shared says
// whether any of the lanes' pages is shared, which is when apart pays.
//
// A loop that changes a chunk's lanes writes a page a snapshot shares into a
// page of the table's own from the start: a copy of the shared one, which the
// loop then reads and writes as it would its own in place. If no row changed,
// the shared page stays, with its hash, and the copy is kept by this thread
// for the next one of its size, so a system whose rows don't change allocates
// nothing from tick to tick. If one did, the copy is the table's page: what
// the loop wrote is never copied again.
//
// Every chunk of every system that changes a component goes through these, so
// what a lane the table alone has costs (written in place) is inline, where a
// world of few rows spent a quarter of its tick calling them, and what a shared
// lane costs is a function of its own in each file (purr_table_lane_apart,
// purr_table_lane_end_apart), not more code at every call.
static inline bool purr_table_lanes_shared(const purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t first,
                                           const uint32_t lanes)
{
    for (uint32_t k = 0; k < lanes; k++) {
        if (purr_page_refs(t->pages[chunk * c->count + first + k]) != 1u) return true;
    }
    return false;
}

// A lane that isn't written in place: a page of its own to write, with the
// rows copied unless the loop writes them all (`apart`).
static inline __attribute__((noinline)) void purr_table_lane_apart(purr_table *t, const purr_columns *c, const uint32_t chunk,
                                                                   const uint32_t column, const bool apart, const uint8_t **in,
                                                                   uint8_t **out)
{
    purr_page *p = t->pages[chunk * c->count + column];
    purr_page *own = purr_page_take(p->size);
    purr_page_start(own, 1, p->size, p->first, 0);
    *out = purr_page_data(own);
    if (apart) { // The loop writes every row: read where they are
        *in = purr_page_data(p);
        return;
    }
    memcpy(purr_page_data(own), purr_page_data(p), (size_t)purr_table_rows(t, c->shift, chunk) * c->sizes[column]);
    *in = *out;
}

static inline void purr_table_lanes_begin(purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t first,
                                          const uint32_t lanes, const bool apart, const uint8_t **in, uint8_t **out)
{
    for (uint32_t k = 0; k < lanes; k++) {
        purr_page *p = t->pages[chunk * c->count + first + k];
        if (!apart && purr_page_refs(p) == 1u) { // This table's alone: in place, and what it hashed to is out of date
            purr_page_dirty(p);
            in[k] = out[k] = purr_page_data(p);
            continue;
        }
        purr_table_lane_apart(t, c, chunk, first + k, apart, &in[k], &out[k]);
    }
}

// A lane written into a page of its own: the table's now if a row changed,
// else let go, the one it took the place of staying.
static inline __attribute__((noinline)) void purr_table_lane_end_apart(purr_table *t, const purr_columns *c, const uint32_t chunk,
                                                                       const uint32_t column, uint8_t *out)
{
    purr_page **p = &t->pages[chunk * c->count + column];
    purr_page *own = (purr_page *)(void *)out - 1;
    const size_t bytes = (size_t)purr_table_rows(t, c->shift, chunk) * c->sizes[column];
    if (purr_same_bytes(out, purr_page_data(*p), bytes)) { // No row changed: still shared, still hashed
        purr_page_give(own);
        return;
    }
    if (own->size > bytes) memset(out + bytes, 0, own->size - bytes); // Past its rows a page is zeros, and this one was whatever it was
    purr_page *was = *p;
    *p = own;
    purr_page_release(was, 1); // Given where the table's alone, as when it wrote apart from a page of its own
}

static inline void purr_table_lanes_end(purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t first,
                                        const uint32_t lanes, uint8_t *const *out)
{
    for (uint32_t k = lanes; k-- > 0;) {
        if (out[k] == purr_page_data(t->pages[chunk * c->count + first + k])) continue; // Written in place
        purr_table_lane_end_apart(t, c, chunk, first + k, out[k]);
    }
}

// The same for a chunk whose rows are written in pieces, by several threads at
// once (purr/jobs.h), which can't each take pages for it.
//
// Before any piece runs, on one thread, purr_table_lanes_begin_pieces makes
// each lane's page the table's to write: where it is, or with `apart`, a page
// of its own that remembers the one it takes the place of, which is where the
// lane is still read. A chunk's lanes are all begun the same way: apart when a
// snapshot shares any of them.
//
// Each piece then asks where its lanes are (purr_table_lanes_piece, which
// changes nothing, and says whether they're apart) and writes its own rows.
// Apart, it writes every one of them, the ones it leaves as they were too: the
// page is whatever it was.
//
// Once every piece is done, on one thread, purr_table_lanes_end_pieces does
// what purr_table_lanes_end does: a page whose rows came out as they were
// goes, and the one it took the place of is the table's again, shared and
// hashed as it was.
void purr_table_lanes_begin_pieces(purr_table *t, const purr_columns *c, uint32_t chunk, uint32_t first, uint32_t lanes,
                                   bool apart);
bool purr_table_lanes_piece(const purr_table *t, const purr_columns *c, uint32_t chunk, uint32_t first, uint32_t lanes,
                            const uint8_t **in, uint8_t **out);
void purr_table_lanes_end_pieces(purr_table *t, const purr_columns *c, uint32_t chunk, uint32_t first, uint32_t lanes);

// The same to change: the page is made this table's own.
static inline void *purr_table_column_mut(purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t column)
{
    purr_page **p = &t->pages[chunk * c->count + column];
    purr_page *page = *p;
    if (__builtin_expect(purr_page_refs(page) == 1u, 1)) { // This table's alone, as purr_page_own leaves it, with nothing written back
        purr_page_dirty(page);
        return purr_page_data(page);
    }
    *p = purr_page_own(page, 1, purr_table_rows(t, c->shift, chunk) * c->sizes[column]);
    return purr_page_data(*p);
}
static inline void *purr_table_cell(purr_table *t, const purr_columns *c, const uint32_t row, const uint32_t column)
{
    uint8_t *rows = (uint8_t *)purr_table_column_mut(t, c, row >> c->shift, column);
    return rows + (size_t)(row & ((1u << c->shift) - 1u)) * c->sizes[column];
}

// Writes an entity column cell without unsharing or dirtying a shared/hashed page when the cell already holds `value`.
static inline void purr_table_set_entity(purr_table *t, const purr_columns *c, const uint32_t row, const uint32_t column,
                                         const purr_entity value)
{
    const uint32_t chunk = row >> c->shift, in = row & ((1u << c->shift) - 1u);
    purr_page *const page = t->pages[chunk * c->count + column];
    purr_entity *const dst = (purr_entity *)purr_page_data(page) + in;
    if (__builtin_expect(purr_page_refs(page) == 1u && page->hashed == UINT32_MAX && page->written == PURR_PAGE_ALL_LINES, 1)) {
        *dst = value;
        return;
    }
    if (purr_entity_equal(*dst, value)) return;
    ((purr_entity *)purr_table_column_mut(t, c, chunk, column))[in] = value;
}

// A new row at the end, zeroed: its number.
uint32_t purr_table_add(purr_table *t, const purr_columns *c);
// Like purr_table_add, without zeroing the row's columns; the caller must
// write every column of the returned row before the table is read or hashed.
uint32_t purr_table_add_raw(purr_table *t, const purr_columns *c);
// Gives a small table's first chunk all its room, so that its cells stay where they are however many rows are added.
void purr_table_stay(purr_table *t, const purr_columns *c);

// Takes a row out, leaving a hole where it was (the last row just goes,
// with the holes before it). Release its text and lists first: the rest of a
// hole is whatever the row held, which nothing reads.
void purr_table_remove(purr_table *t, const purr_columns *c, uint32_t row, purr_entities *entities, uint32_t archetype);

// At the end of a tick, once its changes are in: fills the holes from the end
// when they're more than a 32nd of the rows, telling the entity table where
// each row it moved went.
void purr_table_settle(purr_table *t, const purr_columns *c, purr_entities *entities, uint32_t archetype);

// Counts an archetype's table's holes from its rows again, for a table that
// came as bytes (purr_table_unpack, purr_table_unpack_delta) or was carried
// over by a reload.
void purr_table_count_holes(purr_table *t, const purr_columns *c);

// Takes a row out of a table with no entities, like a world's tasks, moving
// the last row into its place.
void purr_table_remove_row(purr_table *t, const purr_columns *c, uint32_t row);

// Moves a row to another table, as an entity gains or loses a component:
// `map` gives, for each of `to`'s columns, `from`'s column with its values, or
// -1 to leave it zero. Returns its row in `to`, where the entity table finds it.
uint32_t purr_table_move(purr_table *from, const purr_columns *from_columns, uint32_t row, uint32_t from_archetype,
                         purr_table *to, const purr_columns *to_columns, uint32_t to_archetype, const int32_t *map,
                         purr_entities *entities);

// For snapshots: `to` becomes `from`, sharing its pages. The hash covers the
// rows in use, the same for the same rows however the table got there.
void purr_table_copy_pages(purr_table *to, const purr_table *from, const purr_columns *c);
static inline void purr_table_copy(purr_table *to, const purr_table *from, const purr_columns *c)
{
    if ((to->chunks | from->chunks) == 0u) return;
    purr_table_copy_pages(to, from, c);
}
uint64_t purr_table_hash(uint64_t h, const purr_table *t, const purr_columns *c);
// The pages that hash would have to read again (purr/page.h), for whoever hashes them on threads first.
void purr_table_stale(const purr_table *t, const purr_columns *c, purr_stale_pages *s);

// Lets go of its pages, leaving it empty.
void purr_table_free(purr_table *t, const purr_columns *c);

// Some columns of `from` as they are now, for code that reads them later
// while `from` goes on changing: `to` (zeroed at first, and only ever given
// to these two) gets from's counts and holes and its pages of the `count`
// columns named, each with a reference of its own, so whoever writes one
// copies it first (purr/page.h). Its other columns have no page: only the
// columns named are read, with purr_table_column and purr_table_get. What it
// kept before goes. purr_table_unkeep lets go of the pages and keeps its
// room for the next time, or with `all` frees it. Both only while nothing
// else runs on either table.
void purr_table_keep(purr_table *to, const purr_table *from, const purr_columns *c, const uint32_t *columns, uint32_t count);
void purr_table_unkeep(purr_table *to, const purr_columns *c, bool all);

// The table as bytes, for sending a world and carrying it over: its count,
// then each column's rows in use, one column after another. Reading them back
// into an empty table is false when the bytes aren't a table.
uint32_t purr_table_packed_size(const purr_table *t, const purr_columns *c);
void purr_table_pack(const purr_table *t, const purr_columns *c, purr_writer *w);
bool purr_table_unpack(purr_table *t, const purr_columns *c, purr_reader *r);

// The same as part of a delta (purr/delta.h), from `base` (NULL for none):
// its count, then each chunk's columns as regions. Unpacking `t` (empty)
// shares the pages that are the same as the base's.
void purr_table_pack_delta(const purr_table *t, const purr_table *base, const purr_columns *c, purr_delta_writer *d);
bool purr_table_unpack_delta(purr_table *t, const purr_table *base, const purr_columns *c, purr_delta_reader *d);
// Its pages' hashes, and which of them `base` lacks (purr_needs).
void purr_table_hash_pages(const purr_table *t, const purr_columns *c, purr_writer *w);
void purr_table_need_pages(const purr_table *base, const purr_columns *c, purr_needs *n);

// ---------------------------------------------------------------------------
// The queue of structural changes and events a tick or frame records, applied
// at its end. Items stay where they are as more are added, so the one being
// applied can be read while what it does adds more. Snapshots copy it: it's
// empty between ticks but for the players joining and leaving.
//
// An item takes the bytes it's pushed with, so an event of a few bytes costs
// those, whatever the biggest change a game records is. Each starts with its
// size, a uint32_t that pushing sets, which is how the queue goes from one to
// the next: its struct's first member. Sizes are multiples of 8, as items are
// aligned to 8.
//
// Its pages hold whole items, back to back. A task's queue gives the world's
// its pages rather than copies of its items (purr_queue_append).

#define PURR_QUEUE_PAGE 4080u // Bytes of items in each of its pages: with its header, just under 4 KiB

typedef struct purr_queue_page {
    uint32_t used; // Bytes of items in it
    uint32_t room; // Bytes of items it holds: PURR_QUEUE_PAGE, or the size of an item bigger than that
} purr_queue_page; // ...and then its items

typedef struct purr_queue {
    uint32_t count; // Items
    uint32_t pages; // Pages with items in them, in order: pushing fills the last
    uint32_t kept;  // Pages it has, those after `pages` empty: clearing keeps the ones it used
    purr_queue_page **page;
} purr_queue;

// A new item at the end, zeroed, on another page: `size` is a multiple of 8.
void *purr_queue_push_page(purr_queue *q, uint32_t size);

// A new item of `size` bytes at the end, zeroed but for its size.
static inline void *purr_queue_push(purr_queue *q, uint32_t size)
{
    size = size < 8u ? 8u : (size + 7u) & ~7u;
    purr_queue_page *last = q->pages ? q->page[q->pages - 1u] : NULL;
    if (!last || last->room - last->used < size) return purr_queue_push_page(q, size);
    void *item = (uint8_t *)(last + 1) + last->used;
    last->used += size;
    q->count++;
    memset(item, 0, size);
    memcpy(item, &size, sizeof size);
    return item;
}

// Up to *count consecutive zeroed items of one size, on the last page.
// Returns their first item and the number it pushed. The caller fills them
// before pushing anything else; their ordinary size headers are already set.
static inline void *purr_queue_push_run(purr_queue *q, uint32_t size, uint32_t *count)
{
    if (!*count) return NULL;
    size = size < 8u ? 8u : (size + 7u) & ~7u;
    purr_queue_page *last = q->pages ? q->page[q->pages - 1u] : NULL;
    uint32_t n = last ? (last->room - last->used) / size : 0u;
    if (!n) {
        *count = 1u;
        return purr_queue_push_page(q, size);
    }
    if (n > *count) n = *count;
    if (n > UINT32_MAX - q->count) purr_out_of_memory();
    uint8_t *items = (uint8_t *)(last + 1) + last->used;
    last->used += n * size;
    q->count += n;
    memset(items, 0, n * size);
    for (uint32_t i = 0; i < n; i++) memcpy(items + i * size, &size, sizeof size);
    *count = n;
    return items;
}

// A place in a queue: an item's, or the end's.
typedef struct purr_queue_place {
    uint32_t page;
    uint32_t offset;
} purr_queue_place;

// Where the next item pushed will be found from: purr_queue_next from here
// gives what's pushed after this.
static inline purr_queue_place purr_queue_end(const purr_queue *q)
{
    purr_queue_place end = {0u, 0u};
    if (q->pages) {
        end.page = q->pages - 1u;
        end.offset = q->page[q->pages - 1u]->used;
    }
    return end;
}

// The item at `at`, which moves on to the one after it, or NULL at the end:
// `at` stays there, so asking again once more is pushed gives that. Start from
// a zeroed place for the first item.
static inline void *purr_queue_next(const purr_queue *q, purr_queue_place *at)
{
    while (at->page < q->pages) {
        purr_queue_page *page = q->page[at->page];
        if (at->offset < page->used) {
            void *item = (uint8_t *)(page + 1) + at->offset;
            uint32_t size;
            memcpy(&size, item, sizeof size);
            at->offset += size;
            return item;
        }
        if (at->page + 1u == q->pages) return NULL;
        at->page++;
        at->offset = 0;
    }
    return NULL;
}

// Empties it. It keeps the pages it used, for the next tick, and lets go of
// the rest.
void purr_queue_clear(purr_queue *q);

void purr_queue_copy_items(purr_queue *to, const purr_queue *from);
static inline void purr_queue_copy(purr_queue *to, const purr_queue *from)
{
    if ((to->pages | from->pages) == 0u && to->kept <= 1u) return;
    purr_queue_copy_items(to, from);
}

// Puts `from`'s items at the end of `to`, in order, and leaves `from` empty.
// A page with more than a few items goes to `to` as it is, for one of the
// empty pages `to` kept, so that nothing is copied and, once both have had a
// tick like this one, nothing is allocated either.
void purr_queue_append(purr_queue *to, purr_queue *from);
// Of its items, whatever pages they're in.
uint64_t purr_queue_hash(uint64_t h, const purr_queue *q);
void purr_queue_free(purr_queue *q);

uint32_t purr_queue_packed_size(const purr_queue *q);
void purr_queue_pack(const purr_queue *q, purr_writer *w);
// The bytes may come from another machine: `fits` says whether an item is as
// big as what it says it is needs, and one that isn't fails the unpacking.
bool purr_queue_unpack(purr_queue *q, purr_reader *r, bool (*fits)(const void *item));
