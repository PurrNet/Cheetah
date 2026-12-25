#include "purr/rows.h"

#include "purr/list.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Ends the program over a call C got wrong: which function, in which system,
// and what to write instead.
__attribute__((format(printf, 3, 4))) _Noreturn static void stop(const purr_rows *rows, const char *function, const char *format, ...)
{
    fprintf(stderr, "purr: %s, in the system '%s': ", function, rows->system ? rows->system : "?");
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    fflush(stderr);
    abort();
}

static const purr_rows_component *component_of(const purr_rows *rows, const char *function, const uint32_t component)
{
    if (component >= rows->component_count) {
        if (rows->component_count == 0) {
            stop(rows, function, "there's no component %u, because the system has none: 'with', 'without' and singleton parameters "
                                 "don't count",
                 (unsigned)component);
        }
        stop(rows, function, "it has %u component%s, so there's no component %u; they're numbered from 0, in the order of the "
                             "system's parameters",
             (unsigned)rows->component_count, rows->component_count == 1 ? "" : "s", (unsigned)component);
    }
    return &rows->components[component];
}

// The lane a 4-byte field at `offset` is.
static uint32_t lane_of(const purr_rows *rows, const char *function, const purr_rows_component *c, const uint32_t component,
                        const size_t offset)
{
    if (purr_lane_width(c->size) != 4u) {
        stop(rows, function, "component %u is %u bytes, which isn't a multiple of 4; use purr_rows_get and purr_rows_set to read "
                             "and write one row at a time, or make its size a multiple of 4",
             (unsigned)component, (unsigned)c->size);
    }
    if (offset % 4u != 0 || offset >= c->size) {
        stop(rows, function, "no 4-byte field starts at offset %u of component %u (%u bytes); pass offsetof(its struct, the field) "
                             "of a float, an int or an int enum, and read other fields with purr_rows_get",
             (unsigned)offset, (unsigned)component, (unsigned)c->size);
    }
    return (uint32_t)(offset / 4u);
}

static purr_page **page_of(const purr_rows *rows, const purr_rows_component *c, const uint32_t lane)
{
    return &rows->table->pages[rows->chunk * rows->columns->count + c->column + lane];
}

// A lane's rows, to read: wherever they are now.
static const uint8_t *lane_read(const purr_rows *rows, const purr_rows_component *c, const uint32_t lane, const uint32_t width)
{
    return (const uint8_t *)purr_page_data(*page_of(rows, c, lane)) + (size_t)rows->first * width;
}

// The first page a run takes: no lane holds one yet. A run that takes none never looks at `held`, so a system
// that's `mut` to write now and then pays nothing for its lanes in the runs it only reads (a body has 44)
static void held_none(purr_rows *rows)
{
    for (uint32_t i = 0; i < rows->component_count; i++) {
        const purr_rows_component *c = &rows->components[i];
        if (c->held < 0) continue;
        memset(&rows->held[c->held], 0, (size_t)(c->size / purr_lane_width(c->size)) * sizeof *rows->held);
    }
    rows->took = true;
}

// A lane's rows, to write. A page the table alone has is written in place. One
// a snapshot shares is left to it, and the table gets a page of its own with
// the rows in it, which the run's end keeps only if a row changed.
static uint8_t *lane_write(purr_rows *rows, const char *function, const purr_rows_component *c, const uint32_t lane,
                           const uint32_t width)
{
    purr_page **p = page_of(rows, c, lane);
    purr_page *page = *p;
    if (purr_rows_page_own(page)) return (uint8_t *)purr_page_data(page) + (size_t)rows->first * width;
    // The pieces of a chunk write the same pages at once, so those are the
    // table's own before any of them starts
    if (!rows->whole) stop(rows, function, "a piece of a chunk found a page it writes shared with a snapshot");
    purr_page *own = purr_page_take(page->size);
    purr_page_start(own, 1, page->size, page->first, 0);
    memcpy(purr_page_data(own), purr_page_data(page), (size_t)purr_table_rows(rows->table, rows->columns->shift, rows->chunk) * width);
    if (!rows->took) held_none(rows);
    rows->held[(uint32_t)c->held + lane] = page;
    *p = own;
    return (uint8_t *)purr_page_data(own) + (size_t)rows->first * width;
}

static const purr_rows_component *writable(const purr_rows *rows, const char *function, const uint32_t component)
{
    const purr_rows_component *c = component_of(rows, function, component);
    if (c->held < 0) {
        stop(rows, function, "component %u is read-only; to change it, write 'mut' before it in the extern system's declaration",
             (unsigned)component);
    }
    return c;
}

const purr_entity *purr_rows_entities(const purr_rows *rows)
{
    if (!rows->table) return NULL;
    const purr_entity *entities = purr_table_column(rows->table, rows->columns, rows->chunk, 0);
    return entities + rows->first;
}

const float *purr_rows_floats(const purr_rows *rows, const uint32_t component, const size_t offset)
{
    const purr_rows_component *c = component_of(rows, "purr_rows_floats", component);
    return (const float *)(const void *)lane_read(rows, c, lane_of(rows, "purr_rows_floats", c, component, offset), 4u);
}

const int32_t *purr_rows_ints(const purr_rows *rows, const uint32_t component, const size_t offset)
{
    const purr_rows_component *c = component_of(rows, "purr_rows_ints", component);
    return (const int32_t *)(const void *)lane_read(rows, c, lane_of(rows, "purr_rows_ints", c, component, offset), 4u);
}

float *purr_rows_floats_mut(purr_rows *rows, const uint32_t component, const size_t offset)
{
    const purr_rows_component *c = writable(rows, "purr_rows_floats_mut", component);
    const uint32_t lane = lane_of(rows, "purr_rows_floats_mut", c, component, offset);
    return (float *)(void *)lane_write(rows, "purr_rows_floats_mut", c, lane, 4u);
}

int32_t *purr_rows_ints_mut(purr_rows *rows, const uint32_t component, const size_t offset)
{
    const purr_rows_component *c = writable(rows, "purr_rows_ints_mut", component);
    const uint32_t lane = lane_of(rows, "purr_rows_ints_mut", c, component, offset);
    return (int32_t *)(void *)lane_write(rows, "purr_rows_ints_mut", c, lane, 4u);
}

static void check_row(const purr_rows *rows, const char *function, const uint32_t row)
{
    if (row >= rows->count) {
        stop(rows, function, "row %u doesn't exist; the run has %u rows, numbered from 0 to purr_rows_count - 1",
             (unsigned)row, (unsigned)rows->count);
    }
}

void purr_rows_get(const purr_rows *rows, const uint32_t component, const uint32_t row, void *value)
{
    const purr_rows_component *c = component_of(rows, "purr_rows_get", component);
    check_row(rows, "purr_rows_get", row);
    const uint32_t width = purr_lane_width(c->size);
    const uint32_t lanes = c->size / width;
    uint8_t *out = value;
    for (uint32_t k = 0; k < lanes; k++) memcpy(out + (size_t)k * width, lane_read(rows, c, k, width) + (size_t)row * width, width);
}

void purr_rows_set(purr_rows *rows, const uint32_t component, const uint32_t row, const void *value)
{
    const purr_rows_component *c = writable(rows, "purr_rows_set", component);
    check_row(rows, "purr_rows_set", row);
    const uint32_t width = purr_lane_width(c->size);
    const uint32_t lanes = c->size / width;
    const uint8_t *in = value;
    for (uint32_t k = 0; k < lanes; k++) {
        // A lane that's that already stays as it is: its page isn't made the table's own for it
        const uint8_t *next = in + (size_t)k * width;
        if (memcmp(lane_read(rows, c, k, width) + (size_t)row * width, next, width) == 0) continue;
        memcpy(lane_write(rows, "purr_rows_set", c, k, width) + (size_t)row * width, next, width);
    }
}

// One more 64-bit word into a number that's this process's own (nothing of it is hashed or sent, so it's whatever
// mixes fastest): a run's pages are a few hundred words a tick for each system that asks
static inline uint64_t mixed(uint64_t h, const uint64_t word)
{
    h = (h ^ word) * UINT64_C(0x9E3779B97F4A7C15);
    return h ^ h >> 29;
}

// The columns of the fields purr_rows_same and purr_rows_mark_of are asked about: the first, and how many
static uint32_t fields_of(const purr_rows *rows, const char *function, const uint32_t component, const size_t offset,
                          const size_t bytes, uint32_t *lanes)
{
    if (component == PURR_ROWS_ENTITIES) {
        if (offset || bytes) {
            stop(rows, function, "entities have no fields; pass 0 for the offset and the bytes with PURR_ROWS_ENTITIES");
        }
        *lanes = 1;
        return 0; // The entities are the table's first column
    }
    const purr_rows_component *c = component_of(rows, function, component);
    if (purr_lane_width(c->size) != 4u || offset % 4u != 0 || bytes % 4u != 0 || !bytes || offset >= c->size
        || bytes > c->size - offset) {
        stop(rows, function, "bytes %u to %u aren't 4-byte fields of component %u (%u bytes); pass offsetof(its struct, the first "
                             "field) and the size of the fields from there, each a float, an int, an int enum or half a "
                             "long",
             (unsigned)offset, (unsigned)(offset + bytes), (unsigned)component, (unsigned)c->size);
    }
    *lanes = (uint32_t)(bytes / 4u);
    return c->column + (uint32_t)(offset / 4u);
}

// What `lanes` pages hold and which writing of each it is, mixed into the two numbers: false, the numbers as they
// were, when one of them was written since it was last hashed
static bool pages_same(purr_page *const *pages, const uint32_t lanes, uint64_t *content, uint64_t *version)
{
    uint64_t holds = *content;
    uint64_t written = *version;
    for (uint32_t k = 0; k < lanes; k++) {
        const purr_page *p = pages[k];
        // Its hash is of what it holds only until something writes it: nothing is said of it then
        const uint32_t hashed = __atomic_load_n(&p->hashed, __ATOMIC_ACQUIRE);
        if (hashed == UINT32_MAX) return false;
        holds = mixed(mixed(holds, __atomic_load_n(&p->hash, __ATOMIC_RELAXED)), hashed);
        // A version with its page (purr/page.h, Versions): the two name one writing of it
        written = mixed(mixed(written, purr_page_version(p)), (uint64_t)(uintptr_t)p);
    }
    *content = holds;
    *version = written;
    return true;
}

// Which writing of each of `lanes` pages it is, as pages_same makes that number from 0: for a mark, which asks
// for nothing of what they hold
static bool pages_written(purr_page *const *pages, const uint32_t lanes, uint64_t *version)
{
    uint64_t written = 0;
    for (uint32_t k = 0; k < lanes; k++) {
        const purr_page *p = pages[k];
        if (__atomic_load_n(&p->hashed, __ATOMIC_ACQUIRE) == UINT32_MAX) return false;
        written = mixed(mixed(written, purr_page_version(p)), (uint64_t)(uintptr_t)p);
    }
    *version = written;
    return true;
}

bool purr_rows_same(const purr_rows *rows, const uint32_t component, const size_t offset, const size_t bytes, uint64_t *content,
                    uint64_t *version)
{
    if (!rows->table) return false; // A run of no rows has none to keep anything by
    uint32_t lanes;
    const uint32_t first = fields_of(rows, "purr_rows_same", component, offset, bytes, &lanes);
    return pages_same(&rows->table->pages[rows->chunk * rows->columns->count + first], lanes, content, version);
}

// Which writing a heap's page is, into `written`: false when it was written since it was last hashed. `last` is
// the page before it, which rows side by side mostly share: asked once.
static bool heap_page_written(const purr_page *p, const purr_page **last, uint64_t *written)
{
    if (p == *last) return true;
    if (__atomic_load_n(&p->hashed, __ATOMIC_ACQUIRE) == UINT32_MAX) return false;
    *written = mixed(mixed(*written, purr_page_version(p)), (uint64_t)(uintptr_t)p);
    *last = p;
    return true;
}

// The heap the last list looked at was in, and the last page of it: lists side by side mostly share both
typedef struct lists_seen {
    const purr_page *page;
    purr_page *const *pages;
    uint32_t where;
} lists_seen;

// Which writing each page is that the list at `at` is in, into `written`: false where nothing can be said
static bool list_written(const purr_handle at, lists_seen *seen, uint64_t *written)
{
    if (!at) return true; // An empty list: whatever holds it says so itself
    const uint32_t where = purr_handle_where(at);
    if (where == PURR_IN_SCRATCH) return purr_pack_holds(at); // The pack's, which nothing writes
    if (where != seen->where) {
        const purr_heap *heap = purr_heap_read(where);
        if (!heap) return false;
        seen->pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
        seen->where = where;
    }
    const uint64_t block = purr_handle_offset(at);
    const purr_page *p = __atomic_load_n(&seen->pages[block >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    if (!heap_page_written(p, &seen->page, written)) return false;
    const purr_block *b = (const purr_block *)(const void *)((const uint8_t *)purr_page_data(p)
                                                             + (size_t)(block - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT)));
    if (b->b == PURR_LIST_ASSET || !(b->b & PURR_LIST_CHUNKED)) return true; // Its elements are in its block
    const uint32_t chunks = b->b & ~PURR_LIST_CHUNKED;
    const uint64_t *chunk = (const uint64_t *)(const void *)(b + 1);
    for (uint32_t k = 0; k < chunks; k++) {
        const purr_page *of = __atomic_load_n(&seen->pages[chunk[k] >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
        if (!heap_page_written(of, &seen->page, written)) return false;
    }
    return true;
}

bool purr_rows_lists_same(const purr_rows *rows, const uint32_t component, const size_t offset, uint64_t *version)
{
    if (!rows->table) return false;
    uint32_t lanes;
    (void)fields_of(rows, "purr_rows_lists_same", component, offset, sizeof(purr_list), &lanes);
    const purr_rows_component *c = component_of(rows, "purr_rows_lists_same", component);
    const uint32_t lane = (uint32_t)(offset / 4u);
    const uint32_t *lo = (const uint32_t *)(const void *)lane_read(rows, c, lane, 4u);
    const uint32_t *hi = (const uint32_t *)(const void *)lane_read(rows, c, lane + 1u, 4u);
    uint64_t written = *version;
    lists_seen seen = {.where = UINT32_MAX};
    for (uint32_t i = 0; i < rows->count; i++) {
        if (!list_written((purr_handle)lo[i] | (purr_handle)hi[i] << 32, &seen, &written)) return false;
    }
    *version = written;
    return true;
}

bool purr_rows_list_same(const purr_list list, uint64_t *version)
{
    uint64_t written = mixed(*version, list.at);
    lists_seen seen = {.where = UINT32_MAX};
    if (!list_written(list.at, &seen, &written)) return false;
    *version = written;
    return true;
}

bool purr_rows_page_same(const purr_page *page, uint64_t *version)
{
    const purr_page *none = NULL;
    return page != NULL && heap_page_written(page, &none, version);
}

bool purr_rows_list_run_same(const purr_list_cache *run, uint64_t *version)
{
    // No run, or one found before the heap moved a block: where its elements were may be another's now
    if (!run->at || !run->heap || !run->count || __atomic_load_n(&run->heap->moves, __ATOMIC_RELAXED) != run->moves) return false;
    const purr_block *b = run->header;
    if (b->b == PURR_LIST_ASSET) return false; // Its elements are the asset's, in no page of the heap
    // The block the elements are in: the list's own, or the chunk the run is (each has as many as the run)
    const uint64_t block = b->b & PURR_LIST_CHUNKED ? ((const uint64_t *)(const void *)(b + 1))[run->first / run->count]
                                                    : purr_handle_offset(run->at);
    purr_page *const *pages = __atomic_load_n(&run->heap->page, __ATOMIC_ACQUIRE);
    const purr_page *p = __atomic_load_n(&pages[block >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    const purr_page *none = NULL;
    uint64_t written = *version;
    if (!heap_page_written(p, &none, &written)) return false;
    *version = mixed(written, (uint64_t)(run->elements - (const uint8_t *)purr_page_data(p)));
    return true;
}

bool purr_rows_mark_of(const purr_rows *rows, const uint32_t component, const size_t offset, const size_t bytes,
                       purr_rows_mark *mark)
{
    if (!rows->table) return false;
    uint32_t lanes;
    const uint32_t first = fields_of(rows, "purr_rows_mark_of", component, offset, bytes, &lanes);
    uint64_t version;
    if (!pages_written(&rows->table->pages[rows->chunk * rows->columns->count + first], lanes, &version)) return false;
    *mark = (purr_rows_mark){rows->table, rows->chunk, rows->columns->count, first, lanes, version};
    return true;
}

bool purr_rows_mark_holds(const purr_rows_mark *mark)
{
    // A chunk the table no longer has: its rows went, which wrote them
    if (!mark->table || mark->chunk >= mark->table->chunks) return false;
    uint64_t version;
    return pages_written(&mark->table->pages[mark->chunk * mark->columns + mark->first], mark->lanes, &version)
           && version == mark->version;
}

void purr_rows_touch(purr_rows *rows, const uint32_t component, const size_t offset)
{
    const purr_rows_component *c = writable(rows, "purr_rows_touch", component);
    const uint32_t lane = lane_of(rows, "purr_rows_touch", c, component, offset);
    if (!rows->whole) stop(rows, "purr_rows_touch", "this system runs on several threads, so it can't touch a page; add a `mut` "
                                                    "singleton parameter to run it on one");
    purr_page **p = page_of(rows, c, lane);
    purr_page *page = *p;
    purr_page *was = rows->took ? rows->held[(uint32_t)c->held + lane] : NULL;
    if (was) {
        // The run wrote it already, into a page of the table's own: that one stays, whether a row changed or not
        const size_t bytes = (size_t)purr_table_rows(rows->table, rows->columns->shift, rows->chunk) * 4u;
        memset((uint8_t *)purr_page_data(page) + bytes, 0, page->size - bytes); // Past its rows a page is zeros
        rows->held[(uint32_t)c->held + lane] = NULL;
        purr_page_release(was, 1); // The snapshots keep it
        return;
    }
    // The table's alone: its hash is out of date, and the next is another version. One a snapshot shares is left
    // to it, and the table gets a copy, out of date as any copy is
    *p = purr_page_own(page, 1, purr_table_rows(rows->table, rows->columns->shift, rows->chunk) * 4u);
}

void purr_rows_begin(purr_rows *rows, purr_table *table, const purr_columns *columns, const uint32_t chunk, const uint32_t first,
                     const uint32_t count, const bool whole, const purr_rows_component *components, const uint32_t component_count,
                     purr_page **held, const char *system)
{
    // `held` is as generated code left it, which is whatever was there, until a lane takes a page (held_none)
    *rows = (purr_rows){table, columns, components, held, system, component_count, chunk, first, table ? count : 0u, whole, NULL, NULL,
                        false};
}

void purr_rows_after_tick(purr_rows *rows, void (*finish)(void *, const purr_entities *), void *context)
{
    if (!rows->completion) return;
    *rows->completion = (purr_tick_completion){finish, context};
}

void purr_rows_finish_tick(purr_tick_completion *completions, const uint32_t count, const purr_entities *entities)
{
    for (uint32_t i = 0; i < count; i++) {
        if (completions[i].finish) completions[i].finish(completions[i].context, entities);
    }
}

void purr_rows_end(purr_rows *rows)
{
    if (!rows->table || !rows->took) return; // No lane took a page: none to put back
    const uint32_t in_chunk = purr_table_rows(rows->table, rows->columns->shift, rows->chunk);
    for (uint32_t i = rows->component_count; i-- > 0;) {
        const purr_rows_component *c = &rows->components[i];
        if (c->held < 0) continue;
        const uint32_t width = purr_lane_width(c->size);
        for (uint32_t k = c->size / width; k-- > 0;) {
            purr_page *was = rows->held[(uint32_t)c->held + k];
            if (!was) continue; // Not written, or written in place
            purr_page **p = page_of(rows, c, k);
            purr_page *own = *p;
            const size_t bytes = (size_t)in_chunk * width;
            if (purr_same_bytes(purr_page_data(own), purr_page_data(was), bytes)) { // No row changed: still shared, still hashed
                *p = was;
                purr_page_give(own);
                continue;
            }
            memset((uint8_t *)purr_page_data(own) + bytes, 0, own->size - bytes); // Past its rows a page is zeros
            purr_page_release(was, 1); // The snapshots keep it
        }
    }
}
