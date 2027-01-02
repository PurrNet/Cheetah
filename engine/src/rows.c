#include "purr/rows.h"

#include "purr/list.h"
#include "purr/predict_rows.h"
#include "purr/text.h"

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

#undef purr_rows_get // rows.h's with assertions, which ask purr_rows_fits first
#undef purr_rows_set

void purr_rows_fits(const purr_rows *rows, const char *function, const uint32_t component, const size_t room)
{
    const purr_rows_component *c = component_of(rows, function, component);
    if (c->size > room) {
        stop(rows, function, "component %u is %u bytes, and the struct given for it has %u; give the struct every field the component has",
             (unsigned)component, (unsigned)c->size, (unsigned)room);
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
        if (!purr_rows_has(rows, i)) continue; // What one that isn't the system's holds may be a list that went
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
                        false, PURR_ARCHETYPE_NONE, NULL, NULL, 0, NULL};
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

// ---------------------------------------------------------------------------
// By chunk

static uint32_t place_words(const purr_rows_place *place)
{
    return ((1u << place->columns->shift) + 63u) / 64u;
}

static purr_table *place_table(const purr_rows_walk *walk, const purr_rows_place *place)
{
    return (purr_table *)(void *)((uint8_t *)walk->world + place->table);
}

void purr_rows_all_due(purr_rows *rows)
{
    if (!rows->due) stop(rows, "purr_rows_all_due", "the system isn't being asked about a chunk; call it only where purr_rows_asked says true");
    for (uint32_t i = 0; i < rows->count; i += 64u) {
        const uint32_t left = rows->count - i;
        rows->due[i / 64u] = left < 64u ? (UINT64_C(1) << left) - 1u : UINT64_MAX;
    }
}

void purr_rows_ask_again(purr_rows *rows)
{
    if (!rows->walk) stop(rows, "purr_rows_ask_again", "the system isn't asked by chunk; write [ByChunk] before its declaration");
    if (rows->due) stop(rows, "purr_rows_ask_again", "the system is being asked about a chunk already; call it from a run of rows it's handed");
    rows->walk->again = true;
}

void purr_rows_walk_begin(purr_rows_walk *walk, void *world, const purr_entities *entities, const purr_rows_place *places,
                          const uint32_t place_count, const uint32_t component_count, purr_page **held, const char *system)
{
    *walk = (purr_rows_walk){.world = world, .entities = entities, .places = places, .system = system, .held = held,
                             .place_count = place_count, .component_count = component_count, .mark = purr_scratch_mark(), .asking = true};
    // A game can have hundreds of archetypes a system runs on, and rows in a few of them: the rest are passed here, and
    // not looked at again
    walk->used = purr_scratch_memory(((size_t)place_count * sizeof *walk->used + 7u) & ~(size_t)7u);
    uint64_t words = 0;
    uint32_t widest = 1;
    for (uint32_t i = 0; i < place_count; i++) {
        const purr_table *t = place_table(walk, &places[i]);
        if (!t->count) continue;
        const uint32_t each = place_words(&places[i]);
        if (each > widest) widest = each;
        if (words + (uint64_t)each * t->chunks > UINT32_MAX / 2u) purr_out_of_memory();
        walk->used[walk->used_count++] = (purr_rows_used){i, (uint32_t)words};
        words += (uint64_t)each * t->chunks;
        walk->rows += t->count;
    }
    if (!walk->rows) { // Nothing to ask of, and purr_rows_walk_next has nothing to give back
        purr_scratch_reset(walk->mark);
        return;
    }
    // The bits, and a chunk's own after them
    walk->bits = purr_scratch_memory(((size_t)words + widest) * sizeof(uint64_t));
    walk->admitted = walk->bits + words;
    walk->words = (uint32_t)words;
    memset(walk->bits, 0, (size_t)words * sizeof(uint64_t));
}

void purr_rows_walk_begin_filtered(purr_rows_walk *walk, void *world, const purr_entities *entities, const purr_rows_place *places,
                                   const uint32_t place_count, const uint32_t component_count, purr_page **held, const char *system,
                                   const purr_rows_sparse *filters, const purr_rows_sparse_slice *filter_slices)
{
    purr_rows_walk_begin(walk, world, entities, places, place_count, component_count, held, system);
    walk->filters = filters;
    walk->filter_slices = filter_slices;
}

static bool sparse_row_match(const uint8_t *const *pres, const uint8_t *need, const uint32_t active, const uint32_t row)
{
    for (uint32_t f = 0; f < active; f++) {
        if ((pres[f][row] != 0u) != (need[f] != 0u)) return false;
    }
    return true;
}

bool purr_rows_span_next(const purr_table *table, const purr_columns *columns, const uint32_t chunk,
                         const purr_rows_sparse *filters, const uint32_t filter_count,
                         uint32_t *scan, const uint32_t to, uint32_t *run_from, uint32_t *run_to)
{
    uint32_t i = *scan;
    if (i >= to) return false;
    if (filter_count == 1u) {
        if (filters[0].column == UINT16_MAX) {
            *run_from = i;
            *run_to = to;
            *scan = to;
            return true;
        }
        const uint8_t *const p = purr_table_column(table, columns, chunk, filters[0].column);
        const bool need = filters[0].need != 0u;
        const uint32_t left = to - i;
        if (!need) {
            if (purr_bytes_all_zero(p + i, left)) { *run_from = i; *run_to = to; *scan = to; return true; }
            if (purr_bytes_all_nonzero(p + i, left)) { *scan = to; return false; }
            while (i < to && p[i]) i++;
            if (i >= to) { *scan = to; return false; }
            *run_from = i;
            while (i < to && !p[i]) i++;
            *run_to = *scan = i;
            return true;
        }
        if (purr_bytes_all_nonzero(p + i, left)) { *run_from = i; *run_to = to; *scan = to; return true; }
        if (purr_bytes_all_zero(p + i, left)) { *scan = to; return false; }
        while (i < to && !p[i]) i++;
        if (i >= to) { *scan = to; return false; }
        *run_from = i;
        while (i < to && p[i]) i++;
        *run_to = *scan = i;
        return true;
    }
    const uint8_t *pres[16];
    uint8_t need[16];
    uint32_t active = 0u;
    for (uint32_t f = 0u; f < filter_count; f++) {
        if (filters[f].column == UINT16_MAX) continue;
        pres[active] = purr_table_column(table, columns, chunk, filters[f].column);
        need[active] = filters[f].need;
        active++;
    }
    if (!active) { *run_from = i; *run_to = to; *scan = to; return true; }
    while (i < to && !sparse_row_match(pres, need, active, i)) i++;
    if (i >= to) { *scan = to; return false; }
    *run_from = i;
    while (i < to && sparse_row_match(pres, need, active, i)) i++;
    *run_to = *scan = i;
    return true;
}

// Evaluates sparse presence filters into `bits`: returns 1 if all rows pass (bits untouched),
// -1 if no row passes (bits zeroed), or 0 if `bits` holds the exact per-row mask.
static int admit_sparse(const purr_table *t, const purr_columns *cols, const uint32_t chunk, const uint32_t count,
                        const purr_rows_sparse *filters, const uint32_t filter_count, uint64_t *bits, const uint32_t words)
{
    if (filter_count == 1u) {
        const uint8_t *const p = purr_table_column(t, cols, chunk, filters[0].column);
        const bool need = filters[0].need != 0u;
        if (!need ? purr_bytes_all_zero(p, count) : purr_bytes_all_nonzero(p, count)) return 1;
        memset(bits, 0, (size_t)words * sizeof(uint64_t));
        if (!need ? purr_bytes_all_nonzero(p, count) : purr_bytes_all_zero(p, count)) return -1;
        if (!need) {
            for (uint32_t i = 0u; i < count; i++) {
                if (!p[i]) bits[i >> 6] |= UINT64_C(1) << (i & 63u);
            }
        } else {
            for (uint32_t i = 0u; i < count; i++) {
                if (p[i]) bits[i >> 6] |= UINT64_C(1) << (i & 63u);
            }
        }
        return 0;
    }
    const uint8_t *pres[16];
    uint8_t need[16];
    for (uint32_t f = 0u; f < filter_count; f++) {
        pres[f] = purr_table_column(t, cols, chunk, filters[f].column);
        need[f] = filters[f].need;
    }
    memset(bits, 0, (size_t)words * sizeof(uint64_t));
    for (uint32_t i = 0u; i < count; i++) {
        if (sparse_row_match(pres, need, filter_count, i)) bits[i >> 6] |= UINT64_C(1) << (i & 63u);
    }
    return 0;
}

// Which of a chunk's rows are the system's, into walk->admitted: 0, and nothing there, where all of them are
static uint64_t chunk_admitted(purr_rows_walk *walk, const uint32_t place_index, const purr_rows_place *place, const purr_table *t,
                               const uint32_t chunk, const uint32_t count)
{
    const bool whole = purr_table_whole(t, chunk);
    const purr_rows_sparse_slice slice = walk->filter_slices ? walk->filter_slices[place_index] : (purr_rows_sparse_slice){0u, 0u};
    const bool has_filter = place->admits != NULL || slice.count != 0u;
    if (whole && !has_filter) return 0;
    const uint32_t words = (count + 63u) / 64u;
    bool filtered = false;
    if (place->admits) {
        memset(walk->admitted, 0, (size_t)words * sizeof(uint64_t));
        place->admits(walk->world, chunk, count, walk->admitted);
        filtered = true;
    } else if (slice.count) {
        const int fast = admit_sparse(t, place->columns, chunk, count, walk->filters + slice.offset, slice.count, walk->admitted, words);
        if (fast == 1) {
            if (whole) return 0;
        } else if (fast == -1) {
            uint64_t as = PURR_HASH_START;
            for (uint32_t w = 0; w < words; w++) as = mixed(as, 0u);
            return as ? as : 1u;
        } else {
            filtered = true;
        }
    } else {
        memset(walk->admitted, 0, (size_t)words * sizeof(uint64_t));
    }
    const purr_entity *entities = purr_table_column(t, place->columns, chunk, 0);
    uint64_t as = PURR_HASH_START;
    bool all = true;
    for (uint32_t w = 0; w < words; w++) {
        const uint32_t n = count - w * 64u < 64u ? count - w * 64u : 64u;
        const uint64_t every = n == 64u ? UINT64_MAX : (UINT64_C(1) << n) - 1u;
        uint64_t live = filtered ? walk->admitted[w] : every;
        for (uint32_t k = 0; !whole && k < n; k++) {
            if (purr_row_gone(&entities[w * 64u + k])) live &= ~(UINT64_C(1) << k);
        }
        walk->admitted[w] = live;
        all = all && live == every;
        as = mixed(as, live);
    }
    return all ? 0 : as ? as : 1u;
}

static bool walk_ask(purr_rows_walk *walk, purr_rows *rows)
{
    for (; walk->next < walk->used_count; walk->next++, walk->chunk = 0) {
        const purr_rows_used *used = &walk->used[walk->next];
        const purr_rows_place *place = &walk->places[used->place];
        purr_table *t = place_table(walk, place);
        if (walk->chunk >= t->chunks) continue;
        const uint32_t chunk = walk->chunk++;
        const uint32_t count = purr_table_rows(t, place->columns->shift, chunk);
        const uint64_t as = chunk_admitted(walk, used->place, place, t, chunk, count);
        purr_rows_begin(rows, t, place->columns, chunk, 0, count, true, place->components, walk->component_count, walk->held, walk->system);
        rows->entities = walk->entities;
        rows->archetype = place->archetype;
        rows->walk = walk;
        rows->due = walk->bits + used->first + (size_t)chunk * place_words(place);
        rows->admitted = as ? walk->admitted : NULL;
        rows->admitted_as = as;
        return true;
    }
    return false;
}

static int due_order(const void *a, const void *b)
{
    return purr_entity_compare(((const purr_rows_due_row *)a)->key, ((const purr_rows_due_row *)b)->key);
}

// So few rows to hand out that sorting them costs less than going by every row's span: always this many, or one of
// this many of the system's
enum { FEW_ROWS = 32, FEW_OF = 64 };

// Every chunk was asked: the rows to hand out, in the entities' order. False where there are none
static bool walk_gather(purr_rows_walk *walk)
{
    walk->few = NULL;
    walk->few_count = walk->at = walk->in_span = walk->span_count = 0;
    walk->spans = NULL;
    uint64_t due = 0;
    for (uint32_t w = 0; w < walk->words; w++) due += (uint32_t)__builtin_popcountll(walk->bits[w]);
    if (!due) return false;
    if (due > FEW_ROWS && due > walk->rows / FEW_OF) {
        uint32_t *archetypes = purr_scratch_memory((size_t)walk->place_count * sizeof *archetypes);
        for (uint32_t i = 0; i < walk->place_count; i++) archetypes[i] = walk->places[i].archetype;
        walk->spans = purr_entities_ordered_archetype_spans(walk->entities, archetypes, walk->place_count, &walk->span_count);
        return true;
    }
    walk->few = purr_scratch_memory((size_t)due * sizeof *walk->few);
    bool sorted = true;
    for (uint32_t i = 0; i < walk->used_count; i++) {
        const purr_rows_place *place = &walk->places[walk->used[i].place];
        const purr_table *t = place_table(walk, place);
        const uint32_t each = place_words(place);
        for (uint32_t chunk = 0; chunk < t->chunks; chunk++) {
            const uint64_t *bits = walk->bits + walk->used[i].first + (size_t)chunk * each;
            for (uint32_t w = 0; w < each; w++) {
                for (uint64_t left = bits[w]; left; left &= left - 1u) {
                    const uint32_t row = w * 64u + (uint32_t)__builtin_ctzll(left);
                    const purr_entity *entities = purr_table_column(t, place->columns, chunk, 0);
                    const purr_entity key = entities[row];
                    if (walk->after && purr_entity_compare(key, walk->last) <= 0) continue; // Handed out before, or passed
                    if (walk->few_count && purr_entity_compare(walk->few[walk->few_count - 1u].key, key) > 0) sorted = false;
                    walk->few[walk->few_count++] = (purr_rows_due_row){key, walk->used[i].place, (chunk << place->columns->shift) + row};
                }
            }
        }
    }
    if (!sorted) qsort(walk->few, walk->few_count, sizeof *walk->few, due_order);
    return walk->few_count != 0;
}

static void walk_hand(purr_rows_walk *walk, purr_rows *rows, const purr_rows_place *place, const uint32_t row, const uint32_t count)
{
    const uint32_t shift = place->columns->shift;
    purr_rows_begin(rows, place_table(walk, place), place->columns, row >> shift, row & ((1u << shift) - 1u), count, true, place->components,
                    walk->component_count, walk->held, walk->system);
    rows->entities = walk->entities;
    rows->archetype = place->archetype;
    rows->walk = walk;
}

static bool walk_hand_few(purr_rows_walk *walk, purr_rows *rows)
{
    if (walk->at >= walk->few_count) return false;
    const purr_rows_due_row *from = &walk->few[walk->at];
    const purr_rows_place *place = &walk->places[from->place];
    const uint32_t room = 1u << place->columns->shift;
    uint32_t count = 1;
    while (walk->at + count < walk->few_count && from[count].place == from->place && from[count].row == from->row + count
           && (from->row & (room - 1u)) + count < room) count++;
    walk->at += count;
    walk_hand(walk, rows, place, from->row, count);
    return true;
}

// The place of an archetype that has rows
static const purr_rows_used *used_of(const purr_rows_walk *walk, const uint32_t archetype)
{
    // They're in the archetypes' order, which is ascending
    uint32_t low = 0, high = walk->used_count;
    while (low + 1u < high) {
        const uint32_t middle = (low + high) / 2u;
        if (walk->places[walk->used[middle].place].archetype <= archetype) low = middle;
        else high = middle;
    }
    return &walk->used[low];
}

// The next run of marked rows of the spans. One goes on from a chunk into the next in the next call
static bool walk_hand_span(purr_rows_walk *walk, purr_rows *rows)
{
    for (; walk->at < walk->span_count; walk->at++, walk->in_span = 0) {
        const purr_entity_span *span = &walk->spans[walk->at];
        const purr_rows_used *used = used_of(walk, span->archetype);
        const purr_rows_place *place = &walk->places[used->place];
        const uint32_t shift = place->columns->shift, room = 1u << shift;
        const uint64_t *bits = walk->bits + used->first;
        const uint32_t each = place_words(place);
        while (walk->in_span < span->count) {
            const uint32_t row = span->row + walk->in_span;
            const uint32_t in_chunk = row & (room - 1u);
            uint32_t most = span->count - walk->in_span;
            if (most > room - in_chunk) most = room - in_chunk;
            const uint64_t *of = bits + (size_t)(row >> shift) * each;
            const purr_entity *entities = NULL;
            if (walk->after) entities = purr_table_column(place_table(walk, place), place->columns, row >> shift, 0);
            uint32_t skip = 0, count = 0;
            for (; skip < most; skip++) {
                const uint32_t at = in_chunk + skip;
                if (!(of[at >> 6] >> (at & 63u))) { // None of the rest of its word
                    skip += 63u - (at & 63u);
                    continue;
                }
                if (of[at >> 6] >> (at & 63u) & 1u && (!entities || purr_entity_compare(entities[at], walk->last) > 0)) break;
            }
            if (skip >= most) {
                walk->in_span += most;
                continue;
            }
            for (; skip + count < most; count++) {
                const uint32_t at = in_chunk + skip + count;
                if (!(of[at >> 6] >> (at & 63u) & 1u)) break;
            }
            walk->in_span += skip + count;
            walk_hand(walk, rows, place, row + skip, count);
            return true;
        }
    }
    return false;
}

bool purr_rows_walk_next(purr_rows_walk *walk, purr_rows *rows)
{
    if (!walk->rows) return false;
    if (walk->called) { // The call before is over
        if (rows->due) {
            for (uint32_t w = 0; rows->admitted && w < (rows->count + 63u) / 64u; w++) rows->due[w] &= rows->admitted[w];
        } else if (walk->again) {
            const purr_entity *entities = purr_rows_entities(rows);
            walk->last = entities[rows->count - 1u];
        }
        purr_rows_end(rows);
    }
    walk->called = true;
    if (walk->again) {
        walk->again = false;
        walk->after = walk->asking = true;
        walk->next = walk->chunk = 0;
        memset(walk->bits, 0, (size_t)walk->words * sizeof(uint64_t));
    }
    if (walk->asking) {
        if (walk_ask(walk, rows)) return true;
        walk->asking = false;
        if (!walk_gather(walk)) {
            purr_scratch_reset(walk->mark);
            return false;
        }
    }
    if (walk->few ? walk_hand_few(walk, rows) : walk_hand_span(walk, rows)) return true;
    purr_scratch_reset(walk->mark);
    return false;
}
