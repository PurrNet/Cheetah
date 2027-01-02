// A frame's view packet, as a game's generated C writes it (purr/embed_game.h).

#include "purr/embed_game.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/events.h"
#include "purr/map.h"
#include "purr/page.h"
#include "purr/predict_rows.h"
#include "purr/rows.h"

_Static_assert(PURR_PACKET_ENTITY == sizeof(purr_entity) + 16u, "entity packet row layout");
_Static_assert(PURR_PACKET_EVENT == sizeof(purr_entity) + 24u, "event packet header layout");

struct purr_packet_entity_entry { purr_entity key; uint32_t place; };
// (`whole`: all its rows and values were written from, 0 where nothing is said of them, and `size` its bytes)
struct purr_packet_said { uint64_t from, whole; uint32_t stamp, at, size; };
// A chunk's rows of a component as the packet has them (purr_packet_rows_due)
struct purr_packet_part {
    uint64_t shape;       // Its entities, and where the rows are in the packet; 0 where nothing is said of them
    uint64_t now, before; // What the component's lanes held, and the tick before's; 0 where it had none
    uint64_t changed;     // The 64ths in which the two differ...
    uint64_t moving;      // ...or whose rows were more than the two blended: written otherwise at another alpha
    uint64_t eased;       // ...those with a correction
    uint64_t tags;        // Which rows are drawn from the confirmed worlds, and every entity's place in those; 0: can't be named
    uint64_t far_now, far_before; // ...what the component's lanes held in the two confirmed worlds (0: rows not to be compared)
    uint64_t fars, far_changed;   // ...the 64ths with such a row, and those in which the two confirmed worlds differ
    uint32_t alpha;
};
// A list or a map the value being written has in it: where among STRINGS, and which of them it is (purr_packet_hold)
struct purr_packet_hold { purr_handle list; uint32_t type, place, number, stamp; };
// ...and one that's still to be written there
struct purr_packet_fill { purr_packet_fill_fn fill; purr_map what; uint32_t place; };
static uint32_t packet_entity_bucket(purr_entity key, uint32_t capacity)
{ return (uint32_t)purr_hash_end(purr_entity_hash(PURR_HASH_START, key)) & (capacity - 1u); }
static void packet_entity_put(struct purr_packet_entity_entry *entries, uint32_t capacity, purr_entity key, uint32_t place)
{
    uint32_t at = packet_entity_bucket(key, capacity);
    while (!purr_entity_is_null(entries[at].key) && !purr_entity_equal(entries[at].key, key)) at = (at + 1u) & (capacity - 1u);
    entries[at].key = key; entries[at].place = place;
}

// Room for `more` bytes past `*size` in a buffer of `*capacity`, which grows by doubling; false past 4 GiB.
static bool room(uint8_t **bytes, uint32_t *capacity, const uint32_t size, const uint32_t more)
{
    if ((uint64_t)size + more > UINT32_MAX - 8u) return false;
    if (size + more <= *capacity) return true;
    uint64_t grown = *capacity ? *capacity : 4096u;
    while (grown < (uint64_t)size + more) grown *= 2u;
    if (grown > UINT32_MAX - 8u) grown = UINT32_MAX - 8u;
    *bytes = purr_realloc(*bytes, *capacity, (size_t)grown);
    *capacity = (uint32_t)grown;
    return true;
}

static void put_u32(uint8_t *at, const uint32_t v)
{
    memcpy(at, &v, sizeof v);
}

static uint32_t get_u32(const uint8_t *at)
{
    uint32_t v;
    memcpy(&v, at, sizeof v);
    return v;
}

void purr_packet_begin(purr_packet *p)
{
    purr_packet_begin_kept(p, 0);
}

void purr_packet_begin_kept(purr_packet *p, const uint64_t build)
{
    p->pass_size = 0;
    p->pass_local_rows = false;
    p->size = 0;
    p->sections = 0;
    p->text_size = 0;
    p->entry_count = 0;
    // (A map nothing was put in since it was last emptied is empty still)
    if (p->entity_places && p->entity_place_count) memset(p->entity_places, 0, (size_t)p->entity_place_capacity * sizeof *p->entity_places);
    p->entity_place_count = 0;
    p->unplaced = 0;
    p->slot_count = 0;
    p->slot_page_count = 0;
    p->slots_were_same = p->slots_same;
    p->slots_same = false;
    p->part_last = p->part_count;
    p->part_count = 0;
    p->said_last = p->said_count;
    p->said_count = 0;
    p->entities_last = p->entities_from;
    p->entities_from = 0;
    p->entities_said = false;
    if (!build || build != p->build) { // Another build of the game may write the same pages otherwise
        p->part_last = p->said_last = 0;
        p->entities_last = p->parents_from = 0;
    }
    p->build = build;
    if (p->local_places && p->local_place_count) memset(p->local_places, 0, (size_t)p->local_place_capacity * sizeof *p->local_places);
    p->local_place_count = 0;
    purr_packet_grow(p, PURR_PACKET_HEADER, false);
}

uint8_t *purr_packet_entity_rows(purr_packet *p, const uint32_t count)
{
    if (count > (UINT32_MAX - 8u) / PURR_PACKET_ENTITY || !room(&p->bytes, &p->capacity, p->size, count * PURR_PACKET_ENTITY)) purr_out_of_memory();
    uint8_t *at = p->bytes + p->size;
    p->size += count * PURR_PACKET_ENTITY;
    return at;
}

uint8_t *purr_packet_grow(purr_packet *p, const uint32_t size, const bool align8)
{
    const uint32_t start = align8 ? (p->size + 7u) & ~7u : p->size;
    if (!room(&p->bytes, &p->capacity, p->size, (start - p->size) + size)) purr_out_of_memory();
    memset(p->bytes + p->size, 0, (size_t)(start - p->size) + size);
    p->size = start + size;
    return p->bytes + start;
}

uint8_t *purr_packet_section(purr_packet *p, const purr_packet_kind kind, const uint32_t type, const uint32_t count,
                             const uint32_t stride, uint32_t **rows)
{
    const bool has_rows = kind == PURR_PACKET_COMPONENT || kind == PURR_PACKET_COMPONENT_LOCAL;
    const uint64_t row_bytes = has_rows ? ((uint64_t)count * 4u + 7u) & ~7ull : 0u;
    const uint64_t bytes = row_bytes + (uint64_t)count * stride;
    if (bytes > UINT32_MAX / 2u) purr_out_of_memory();
    // Every component row and value is filled by the writer. Clear only alignment
    // and reserved bytes, including the four bytes after an odd row count.
    const uint32_t start = (p->size + 7u) & ~7u;
    const uint32_t size = PURR_PACKET_SECTION + (uint32_t)bytes;
    if (!room(&p->bytes, &p->capacity, p->size, start - p->size + size)) purr_out_of_memory();
    uint8_t *header = p->bytes + start;
    memset(p->bytes + p->size, 0, start - p->size);
    p->size = start + size;
    put_u32(header + 20, 0);
    if (has_rows && (count & 1u)) put_u32(header + PURR_PACKET_SECTION + row_bytes - 4u, 0);
    put_u32(header, (uint32_t)kind);
    put_u32(header + 4, type);
    put_u32(header + 8, count);
    put_u32(header + 12, stride);
    put_u32(header + 16, (uint32_t)bytes);
    p->sections++;
    p->section_at = start;
    p->section_from = purr_packet_from(purr_packet_from(1u, (uint64_t)type << 32 | (uint32_t)kind), (uint64_t)count << 32 | start);
    p->section_same = true;
    if (rows) *rows = has_rows ? (uint32_t *)(void *)(header + PURR_PACKET_SECTION) : NULL;
    return header + PURR_PACKET_SECTION + row_bytes;
}

// The next entry's place where the ones there's room for are used up: one a dropped event had, or one more
static uint32_t entry_place(purr_packet *p)
{
    if (p->entry_spare) {
        const uint32_t place = p->entry_spare - 1u;
        p->entry_spare = p->entries[place * 2u];
        if (!p->entry_spare) p->entry_limit = p->entry_capacity;
        return place;
    }
    const uint32_t grown = p->entry_capacity ? p->entry_capacity * 2u : 256u;
    if (grown < p->entry_capacity || grown > UINT32_MAX / 8u) purr_out_of_memory();
    p->entries = purr_realloc(p->entries, (size_t)p->entry_capacity * 2u * sizeof *p->entries,
                              (size_t)grown * 2u * sizeof *p->entries);
    p->entry_capacity = p->entry_limit = grown;
    return p->entry_count++;
}

// An entry for `size` bytes at `offset` of STRINGS' bytes: what a field holds for them.
static uint32_t add_entry(purr_packet *p, const uint32_t offset, const uint32_t size)
{
    const uint32_t place = p->entry_count + 1u >= p->entry_limit ? entry_place(p) : p->entry_count++;
    p->entries[place * 2u] = offset;
    p->entries[place * 2u + 1u] = size;
    return place + 1u;
}

// STRINGS' bytes to a multiple of 8, zeroed, so each entry starts where any element can be read in place.
static void align_text(purr_packet *p)
{
    const uint32_t pad = (8u - (p->text_size & 7u)) & 7u;
    if (!pad) return;
    if (!room(&p->text, &p->text_capacity, p->text_size, pad)) purr_out_of_memory();
    memset(p->text + p->text_size, 0, pad);
    p->text_size += pad;
}

static uint32_t put_text(purr_packet *p, const void *bytes, const uint32_t size)
{
    align_text(p);
    if (!room(&p->text, &p->text_capacity, p->text_size, size)) purr_out_of_memory();
    memcpy(p->text + p->text_size, bytes, size);
    const uint32_t offset = p->text_size;
    p->text_size += size;
    return offset;
}

uint32_t purr_packet_text(purr_packet *p, const void *bytes, const uint32_t size)
{
    return size && bytes ? add_entry(p, put_text(p, bytes, size), size) : 0u;
}

static struct purr_packet_hold *hold_of(struct purr_packet_hold *holds, const uint32_t capacity, const uint32_t stamp, const uint32_t type,
                                        const purr_handle list)
{
    uint32_t at = (uint32_t)purr_hash_end(purr_hash_u64(purr_hash_u64(PURR_HASH_START, list), type)) & (capacity - 1u);
    while (holds[at].stamp == stamp && (holds[at].list != list || holds[at].type != type)) at = (at + 1u) & (capacity - 1u);
    return &holds[at];
}

void purr_packet_holds(purr_packet *p, const bool done)
{
    if (!done) {
        if (p->holding++) return;
        p->hold_count = 0;
        if (++p->hold_stamp) return;
        if (p->holds) memset(p->holds, 0, (size_t)p->hold_capacity * sizeof *p->holds);
        p->hold_stamp = 1u;
    } else p->holding--;
}

// What those asked for hold, and then what those do
static void write_fills(purr_packet *p)
{
    for (uint32_t i = 0; i < p->fill_count; i++) {
        const struct purr_packet_fill one = p->fills[i];
        const uint64_t mark = purr_scratch_mark();
        one.fill(p, one.place, &one.what);
        purr_scratch_reset(mark);
    }
    p->fill_count = 0;
}

uint64_t purr_packet_hold(purr_packet *p, const uint32_t type, const void *what, const bool map, const purr_packet_fill_fn fill)
{
    struct purr_packet_fill asked = {.fill = fill};
    memcpy(&asked.what, what, map ? sizeof(purr_map) : sizeof(purr_list));
    const purr_handle list = asked.what.entries.at;
    purr_packet_holds(p, false);
    if (p->hold_count * 2u >= p->hold_capacity) {
        const uint32_t grown = p->hold_capacity ? p->hold_capacity * 2u : 64u;
        if (grown > UINT32_MAX / 64u) purr_out_of_memory();
        struct purr_packet_hold *const more = purr_alloc((size_t)grown * sizeof *more);
        memset(more, 0, (size_t)grown * sizeof *more);
        for (uint32_t i = 0; i < p->hold_capacity; i++) {
            const struct purr_packet_hold *const had = &p->holds[i];
            if (had->stamp == p->hold_stamp) *hold_of(more, grown, p->hold_stamp, had->type, had->list) = *had;
        }
        free(p->holds);
        p->holds = more;
        p->hold_capacity = grown;
    }
    struct purr_packet_hold *const at = hold_of(p->holds, p->hold_capacity, p->hold_stamp, type, list);
    uint64_t said = (uint64_t)at->number << 32 | PURR_PACKET_AGAIN | at->place;
    if (at->stamp != p->hold_stamp) {
        said = asked.place = add_entry(p, 0, 0);
        *at = (struct purr_packet_hold){list, type, asked.place, ++p->hold_count, p->hold_stamp};
        if (p->fill_count == p->fill_capacity) {
            const uint32_t grown = p->fill_capacity ? p->fill_capacity * 2u : 16u;
            if (grown > UINT32_MAX / 64u) purr_out_of_memory();
            p->fills = purr_realloc(p->fills, (size_t)p->fill_capacity * sizeof *p->fills, (size_t)grown * sizeof *p->fills);
            p->fill_capacity = grown;
        }
        p->fills[p->fill_count++] = asked;
        if (p->fill_count == 1u) write_fills(p);
    }
    purr_packet_holds(p, true);
    return said;
}

void purr_packet_held(purr_packet *p, const uint32_t place, const void *bytes, const uint32_t size)
{
    const uint32_t offset = put_text(p, bytes, size), at = (place - 1u) * 2u;
    p->entries[at] = offset;
    p->entries[at + 1u] = size;
}

uint32_t purr_packet_list(purr_packet *p, const purr_list list, const uint32_t element)
{
    const int32_t count = purr_list_count(list);
    if (count <= 0 || !element || (uint64_t)count * element > UINT32_MAX / 4u) return 0;
    const uint32_t size = (uint32_t)count * element;
    align_text(p);
    if (!room(&p->text, &p->text_capacity, p->text_size, size)) purr_out_of_memory();
    uint8_t *to = p->text + p->text_size;
    purr_list_copy_to(list, to, (uint32_t)count, element);
    const uint32_t offset = p->text_size;
    p->text_size += size;
    return add_entry(p, offset, size);
}

// A map of entities to their places: the match's, or the local entities'
static uint32_t places_find(const struct purr_packet_entity_entry *entries, const uint32_t capacity, const purr_entity entity)
{
    if (purr_entity_is_null(entity) || !capacity) return PURR_PACKET_NONE;
    uint32_t at = packet_entity_bucket(entity, capacity);
    while (!purr_entity_is_null(entries[at].key)) {
        if (purr_entity_equal(entries[at].key, entity)) return entries[at].place;
        at = (at + 1u) & (capacity - 1u);
    }
    return PURR_PACKET_NONE;
}

static void places_put(struct purr_packet_entity_entry **entries, uint32_t *capacity, uint32_t *count, const purr_entity entity,
                       const uint32_t place)
{
    if (purr_entity_is_null(entity) || place == PURR_PACKET_NONE) return;
    const bool found = places_find(*entries, *capacity, entity) != PURR_PACKET_NONE;
    if (!found && (uint64_t)(*count + 1u) * 2u >= *capacity) {
        const uint64_t grown = *capacity ? (uint64_t)*capacity * 2u : 64u;
        if (grown > UINT32_MAX || grown > SIZE_MAX / sizeof **entries) purr_out_of_memory();
        struct purr_packet_entity_entry *next = purr_alloc_zeroed((size_t)grown, sizeof *next);
        for (uint32_t i = 0; i < *capacity; i++)
            if (!purr_entity_is_null((*entries)[i].key)) packet_entity_put(next, (uint32_t)grown, (*entries)[i].key, (*entries)[i].place);
        free(*entries); *entries = next; *capacity = (uint32_t)grown;
    }
    packet_entity_put(*entries, *capacity, entity, place);
    if (!found) (*count)++;
}

void purr_packet_slots(purr_packet *p, const uint32_t slots)
{
    if (slots > p->slot_capacity) {
        const uint64_t grown = (uint64_t)slots + slots / 2u + 64u;
        free(p->place_of_slot);
        free(p->slot_of_place);
        free(p->slot_hint);
        if (grown > UINT32_MAX || grown > SIZE_MAX / sizeof *p->place_of_slot) purr_out_of_memory();
        p->place_of_slot = purr_alloc_zeroed((size_t)grown, sizeof *p->place_of_slot);
        p->slot_of_place = purr_alloc_zeroed((size_t)grown, sizeof *p->slot_of_place);
        p->slot_hint = purr_alloc_zeroed((size_t)grown, sizeof *p->slot_hint);
        p->slot_capacity = (uint32_t)grown;
        p->slot_last = 0; // The last packet's went with the room it had: this packet looks each entity up
    }
    // What the last packet had at each place is this one's hint (purr_packet_slot_hinted), and its room this one's
    uint32_t *const last = p->slot_of_place;
    p->slot_of_place = p->slot_hint;
    p->slot_hint = last;
    p->slot_hint_count = p->slot_last;
    p->slot_last = slots;
    if (slots) {
        memset(p->place_of_slot, 0xFF, (size_t)slots * sizeof *p->place_of_slot); // PURR_PACKET_NONE, each
        memset(p->slot_of_place, 0xFF, (size_t)slots * sizeof *p->slot_of_place);
    }
    p->slot_count = slots;
}

void purr_packet_slots_same(purr_packet *p, const purr_entities *now, const purr_entities *before)
{
    const uint32_t pages = before ? (purr_entity_slots_used(now) + (1u << PURR_ENTITY_PAGE_SHIFT) - 1u) >> PURR_ENTITY_PAGE_SHIFT : 0u;
    if (pages > p->slot_page_capacity) {
        free(p->slot_page_same);
        p->slot_page_capacity = pages + pages / 2u + 16u;
        p->slot_page_same = purr_alloc_zeroed(p->slot_page_capacity, sizeof *p->slot_page_same);
    }
    p->slots_now = now;
    p->slots_before = before;
    bool same = pages > 0;
    for (uint32_t i = 0; i < pages; i++) {
        p->slot_page_same[i] = purr_entities_page_shared(now, before, i);
        same &= p->slot_page_same[i] != 0;
    }
    p->slot_page_count = pages;
    p->slots_same = same;
}

// ---------------------------------------------------------------------------
// Kept parts

static uint32_t next_stamp(purr_packet *p)
{
    if (!++p->stamp) p->stamp = 1u;
    return p->stamp;
}

static void *grown(void *had, uint32_t *capacity, const uint32_t wanted, const size_t size)
{
    if (wanted <= *capacity) return had;
    const uint64_t room = (uint64_t)wanted + wanted / 2u + 16u;
    if (room > UINT32_MAX || room > SIZE_MAX / size) purr_out_of_memory();
    void *const now = purr_realloc(had, *capacity * size, (size_t)room * size);
    *capacity = (uint32_t)room;
    return now;
}

// What a page holds, into the number: 0 where it was written since it was hashed. The same bytes give the same number,
// whichever tick's page has them.
static uint64_t page_from(const uint64_t from, const purr_page *page)
{
    const uint32_t hashed = __atomic_load_n(&page->hashed, __ATOMIC_ACQUIRE);
    if (hashed == UINT32_MAX) return 0;
    return purr_packet_from(purr_packet_from(from, __atomic_load_n(&page->hash, __ATOMIC_RELAXED)), hashed);
}

// Same for hidden pages (purr_far) that world hashing never visits: hash once on first packet read.
static uint64_t page_from_hashed(const uint64_t from, purr_page *page, const uint32_t bytes)
{
    const uint32_t hashed = __atomic_load_n(&page->hashed, __ATOMIC_ACQUIRE);
    const uint64_t hash = hashed == bytes ? __atomic_load_n(&page->hash, __ATOMIC_RELAXED) : purr_page_hash(page, bytes);
    return purr_packet_from(purr_packet_from(from, hash), bytes);
}

// By the writing of each page, and not by what it holds
uint64_t purr_packet_entities_from(const purr_entities *t)
{
    uint64_t version = 0, from = purr_packet_from(1u, t->next_unused);
    for (uint32_t i = 0; i < t->pages; i++) {
        if (!purr_rows_page_same(t->page[i], &version)) return 0;
    }
    return purr_packet_from(from, version);
}

uint64_t purr_packet_columns_from(uint64_t from, const purr_table *t, const purr_columns *c, const uint32_t column, const uint32_t lanes)
{
    from = purr_packet_from(from, t->count);
    for (uint32_t chunk = 0; from && chunk < t->chunks; chunk++) {
        for (uint32_t k = 0; from && k < lanes; k++) from = page_from(from, t->pages[chunk * c->count + column + k]);
    }
    return from;
}

uint64_t purr_packet_columns_from_hashed(uint64_t from, const purr_table *t, const purr_columns *c, const uint32_t column, const uint32_t lanes)
{
    from = purr_packet_from(from, t->count);
    for (uint32_t chunk = 0; from && chunk < t->chunks; chunk++) {
        const uint32_t rows = purr_table_rows(t, c->shift, chunk);
        for (uint32_t k = 0; from && k < lanes; k++) {
            from = page_from_hashed(from, t->pages[chunk * c->count + column + k], rows * c->sizes[column + k]);
        }
    }
    return from;
}

uint64_t purr_packet_list_from(const purr_list list)
{
    uint64_t version = 0;
    return purr_rows_list_same(list, &version) ? purr_packet_from(1u, version) : 0;
}

bool purr_packet_entities_kept(purr_packet *p, const uint64_t from, uint32_t *live, const uint32_t tables, uint32_t *count)
{
    if (!from || from != p->entities_last || p->live_count != tables) return false;
    memcpy(live, p->live, (size_t)tables * sizeof *live);
    *count = p->entities_count;
    p->entities_from = from;
    p->entities_said = true;
    p->size += *count * PURR_PACKET_ENTITY;
    p->slot_count = p->slot_last; // Each one's slot, and each slot's place, as they were found
    return true;
}

void purr_packet_entities_keep(purr_packet *p, const uint64_t from, const uint32_t *live, const uint32_t tables, const uint32_t count)
{
    p->live = grown(p->live, &p->live_capacity, tables, sizeof *p->live);
    memcpy(p->live, live, (size_t)tables * sizeof *live);
    p->live_count = tables;
    p->entities_from = from;
    p->entities_count = count;
    p->entities_said = true;
    p->entities_stamp = 0; // Another one, which the packet's end gives them
    p->child_count = 0;
}

bool purr_packet_parents_kept(purr_packet *p, const uint64_t from)
{
    if (p->entities_stamp && from && from == p->parents_from) return true;
    for (uint32_t i = 0; i < p->child_count; i++) {
        put_u32(p->bytes + PURR_PACKET_HEADER + (size_t)p->children[i] * PURR_PACKET_ENTITY + 24u, PURR_PACKET_NONE);
    }
    p->child_count = 0;
    p->parents_from = from;
    p->entities_stamp = 0;
    return false;
}

void purr_packet_parent(purr_packet *p, const uint32_t child, const uint32_t parent)
{
    p->children = grown(p->children, &p->child_capacity, p->child_count + 1u, sizeof *p->children);
    p->children[p->child_count++] = child;
    put_u32(p->bytes + PURR_PACKET_HEADER + (size_t)child * PURR_PACKET_ENTITY + 24u, parent);
}

static uint64_t lanes_from(purr_page *const *pages, const uint32_t lanes)
{
    uint64_t from = 1u;
    for (uint32_t k = 0; from && k < lanes; k++) from = page_from(from, pages[k]);
    return from;
}

// The 64ths of a chunk's `count` rows that hold something else in `a` than in `b`, in any of the lanes
static uint64_t rows_changed(purr_page *const *a, purr_page *const *b, const uint32_t *widths, const uint32_t lanes,
                             const uint32_t count, const uint32_t shift)
{
    const uint32_t groups = ((count - 1u) >> shift) + 1u;
    const uint64_t all = groups < 64u ? (UINT64_C(1) << groups) - 1u : UINT64_MAX;
    uint64_t changed = 0;
    for (uint32_t k = 0; k < lanes && changed != all; k++) {
        if (a[k] == b[k]) continue;
        if (a[k]->size != b[k]->size) return UINT64_MAX;
        const uint8_t *const x = purr_page_data(a[k]), *const y = purr_page_data(b[k]);
        const size_t step = (size_t)widths[k] << shift, bytes = (size_t)widths[k] * count;
        for (uint32_t g = 0; g < groups; g++) {
            if (changed >> g & 1u) continue;
            const size_t at = g * step, size = bytes - at < step ? bytes - at : step;
            if (!purr_same_bytes(x + at, y + at, size)) changed |= UINT64_C(1) << g;
        }
    }
    return changed;
}

// ...and those with an entity that wasn't in the same row the tick before, or not there, or that jumped since: its
// slot is another
static uint64_t rows_apart(const purr_packet *p, const purr_packet_rows *r, const purr_entity *entities)
{
    uint64_t apart = 0;
    if (p->slots_same) return 0;
    if (!p->slots_before) return UINT64_MAX;
    uint32_t place = r->place;
    for (uint32_t i = 0; i < r->count; i++) {
        if (purr_row_gone(&entities[i])) continue;
        const uint32_t slot = place < p->slot_count ? p->slot_of_place[place] : UINT32_MAX, page = slot >> PURR_ENTITY_PAGE_SHIFT;
        place++;
        if (slot != UINT32_MAX && page < p->slot_page_count) {
            if (p->slot_page_same[page]) continue;
            const purr_entity_slot *const is = purr_entity_slot_of(p->slots_now, slot), *const was = purr_entity_slot_of(p->slots_before, slot);
            if (was->state == PURR_ENTITY_ALIVE && purr_entity_equal(was->entity, is->entity) && was->snaps == is->snaps
                && was->archetype == is->archetype && was->row == is->row) {
                continue;
            }
        }
        apart |= UINT64_C(1) << (i >> r->shift);
    }
    return apart;
}

// ...and those with an entity a correction is being eased out of
static uint64_t rows_eased(const purr_packet *p, const purr_packet_rows *r, const purr_entity *entities)
{
    if (!r->corrects || !p->eased) return 0;
    const uint32_t places = r->count - (r->now->holes ? r->now->chunk_holes[r->chunk] : 0u), end = r->place + places;
    bool any = false;
    for (uint32_t at = r->place; !any && at < end; at = (at | 63u) + 1u) any = p->eased_places[at >> 6] >> (at & 63u) != 0u;
    uint64_t eased = 0;
    for (uint32_t i = 0, place = r->place; any && i < r->count; i++) {
        if (purr_row_gone(&entities[i])) continue;
        if (p->eased_places[place >> 6] >> (place & 63u) & 1u) eased |= UINT64_C(1) << (i >> r->shift);
        place++;
    }
    return eased;
}

void purr_packet_far(purr_packet *p, const purr_entities *drawn, const purr_entities *confirmed, const purr_entities *before)
{
    const uint32_t pages = (purr_entity_slots_used(drawn) + (1u << PURR_ENTITY_PAGE_SHIFT) - 1u) >> PURR_ENTITY_PAGE_SHIFT;
    if (pages > p->far_page_capacity) {
        free(p->far_page_same);
        p->far_page_capacity = pages + pages / 2u + 16u;
        p->far_page_same = purr_alloc_zeroed(p->far_page_capacity, sizeof *p->far_page_same);
    }
    bool all_same = pages > 0u;
    for (uint32_t i = 0; i < pages; i++) {
        const uint8_t same = purr_entities_page_shared(drawn, confirmed, i) && (!before || purr_entities_page_shared(confirmed, before, i));
        p->far_page_same[i] = same;
        all_same &= same != 0u;
    }
    p->far_page_count = pages;
    const uint64_t a = purr_packet_entities_from(drawn), b = purr_packet_entities_from(confirmed);
    p->far_same = a && a == b;
    p->far_all_same = all_same;
    p->far_entities = a && b ? purr_packet_from(a, b) : 0u;
}

// A chunk's lanes in a confirmed world, as a number: 0 where its rows aren't the same entities' as the drawn world's
static uint64_t far_lanes(const purr_packet_rows *r, const purr_table *t, const uint64_t entities)
{
    const uint32_t first = r->chunk << r->columns->shift, room = 1u << r->columns->shift;
    if (t->count <= first || (t->count - first < room ? t->count - first : room) != r->count) return 0;
    purr_page *const *const pages = &t->pages[r->chunk * r->columns->count];
    return entities && page_from(1u, pages[0]) == entities ? lanes_from(pages + r->column, r->lanes) : 0;
}

// The 64ths with a row drawn from the confirmed worlds, which is never blended with this world's of the tick before
static uint64_t rows_drawn_far(const purr_packet_rows *r, bool *const all_far)
{
    if (all_far) *all_far = false;
    if (!r->far_now || !r->count) return 0;
    const uint8_t *const tags = purr_page_data(r->now->pages[r->chunk * r->columns->count + r->far_column]);
    if (purr_bytes_all_zero(tags, r->count)) return 0;
    if (purr_bytes_all_nonzero(tags, r->count)) {
        if (all_far) *all_far = true;
        const uint32_t last = (r->count - 1u) >> r->shift;
        return last >= 63u ? UINT64_MAX : (UINT64_C(2) << last) - 1u;
    }
    uint64_t fars = 0;
    for (uint32_t i = 0; i < r->count; i++) fars |= (uint64_t)(tags[i] != 0) << (i >> r->shift);
    return fars;
}

// The 64ths to write for the rows drawn from the confirmed worlds, by what those hold, as purr_packet_rows_due goes by
// what the drawn world does. `had` is what the last packet's rows were written from, NULL where they were others
static uint64_t rows_far(const purr_packet *p, const purr_packet_rows *r, const struct purr_packet_part *had,
                         struct purr_packet_part *part, bool *const all_far)
{
    if (all_far) *all_far = false;
    if (!r->far_now) return had && had->fars ? UINT64_MAX : 0u;
    purr_page *const *const now = &r->now->pages[r->chunk * r->columns->count];
    part->fars = rows_drawn_far(r, all_far);
    if (!part->fars) return had && had->fars ? UINT64_MAX : 0u;
    const bool far_blended = r->blends && r->far_before && p->far_alpha < 1.0f;
    part->tags = p->far_entities ? purr_packet_from(page_from_hashed(p->far_entities, now[r->far_column], r->count), far_blended) : 0u;
    const uint64_t entities = page_from(1u, now[0]);
    part->far_now = far_lanes(r, r->far_now, entities);
    part->far_before = far_blended ? far_lanes(r, r->far_before, entities) : part->far_now;
    const bool named = part->far_now && part->far_before;
    const bool same_tags = had && part->tags && had->tags == part->tags && named;
    if (!far_blended && same_tags && had->far_now == part->far_now) return 0u;
    if (!named) part->far_changed = UINT64_MAX;
    else if (part->far_now == part->far_before) part->far_changed = 0;
    else if (had && had->far_now == part->far_now && had->far_before == part->far_before) part->far_changed = had->far_changed;
    else {
        const uint32_t at = r->chunk * r->columns->count + r->column;
        part->far_changed = rows_changed(r->far_now->pages + at, r->far_before->pages + at, &r->columns->sizes[r->column], r->lanes, r->count,
                                         r->shift);
    }
    if (!same_tags || (far_blended && !p->far_all_same)) return UINT64_MAX;
    const uint64_t others = had->far_now == part->far_now ? 0u : had->far_now == part->far_before ? part->far_changed : UINT64_MAX;
    return part->fars & (others | (far_blended ? part->far_changed | had->far_changed : 0u));
}

void purr_packet_eased(purr_packet *p, const purr_attached *corrections, const purr_columns *columns, const purr_entities *t)
{
    const uint32_t count = corrections ? corrections->rows.count : 0u, places = p->slot_count;
    p->eased = count && count <= places / 8u;
    p->eased_most = count && !p->eased;
    if (!p->eased) return;
    const uint32_t words = (places >> 6) + 1u;
    p->eased_places = grown(p->eased_places, &p->eased_capacity, words, sizeof *p->eased_places);
    memset(p->eased_places, 0, words * sizeof *p->eased_places);
    for (uint32_t row = 0; row < count; row++) {
        const uint32_t place = purr_packet_slot_place(p, purr_entity_slot_index(t, purr_attached_entity(corrections, columns, row)));
        if (place < places) p->eased_places[place >> 6] |= UINT64_C(1) << (place & 63u);
    }
}

// ...and all of those that aren't blended in pairs: `alone` has the ones eased and the ones drawn from the confirmed worlds
static uint64_t blended_apart(const purr_packet *p, const purr_packet_rows *r, purr_page *const *now,
                              purr_page *const *before, const uint32_t first, const purr_entity *entities, const uint64_t alone)
{
    const bool same_ent_chunk = before && before[0] == now[0] && r->before->count - first >= r->count
        && p->slots_now && p->slots_before && p->slot_page_count > 0u
        && (p->slots_now->correction_marks | p->slots_before->correction_marks) == 0u;
    return (same_ent_chunk ? 0u : rows_apart(p, r, entities)) | alone;
}

void purr_packet_rows_due(purr_packet *p, purr_packet_rows *r)
{
    const purr_columns *const c = r->columns;
    const uint32_t first = r->chunk << c->shift, room = 1u << c->shift;
    purr_page *const *const now = &r->now->pages[r->chunk * c->count];
    r->count = r->now->count - first < room ? r->now->count - first : room;
    r->from = r->to = 0;
    r->shift = r->count > 64u ? 26u - (uint32_t)__builtin_clz(r->count - 1u) : 0u;
    r->due = r->apart = UINT64_MAX;
    r->far_none = r->far_now == NULL;
    r->far_all = false;

    const uint32_t at = p->part_count++;
    p->parts = grown(p->parts, &p->part_capacity, at + 1u, sizeof *p->parts);
    const struct purr_packet_part had = at < p->part_last ? p->parts[at] : (struct purr_packet_part){0};
    struct purr_packet_part *const part = &p->parts[at];
    *part = (struct purr_packet_part){0};
    if (!r->named || (r->corrects && p->eased_most)) {
        p->section_same = false;
        return;
    }

    const bool blended = r->blends && r->before;
    purr_page *const *const before = r->before && r->before->count > first ? &r->before->pages[r->chunk * c->count] : NULL;
    uint64_t shape = page_from(1u, now[0]); // Its entities, and its holes among them
    uint64_t from = 0;
    if (shape) {
        shape = purr_packet_from(shape, (uint64_t)r->chunk << 32 | r->count);
        shape = purr_packet_from(shape, (uint64_t)r->place << 32 | r->column);
        shape = purr_packet_from(shape, (uint64_t)((const uint8_t *)r->rows - p->bytes) << 32 | (uint32_t)(r->values - p->bytes));
        shape = purr_packet_from(shape, blended);
        from = lanes_from(now + r->column, r->lanes);
    }
    if (!shape || !from) {
        if (blended) {
            const purr_entity *const entities = purr_page_data(now[0]);
            r->apart = blended_apart(p, r, now, before, first, entities, rows_eased(p, r, entities) | rows_drawn_far(r, NULL));
        }
        p->section_same = false;
        return;
    }
    const uint64_t was = before ? lanes_from(before + r->column, r->lanes) : 0;
    const bool same_ticks = had.shape == shape && had.now == from && had.before == was;
    const bool next_tick = had.shape == shape && was && had.now == was;
    uint64_t changed = UINT64_MAX;
    if (was == from) changed = 0;
    else if (same_ticks) changed = had.changed;
    else if (was && (blended || next_tick)) {
        changed = rows_changed(now + r->column, before + r->column, &c->sizes[r->column], r->lanes, r->count, r->shift);
    }
    uint32_t alpha;
    memcpy(&alpha, &r->alpha, sizeof alpha);
    const purr_entity *const entities = purr_page_data(now[0]);
    const uint64_t eased = rows_eased(p, r, entities);
    struct purr_packet_part far = {0};
    bool all_far = false;
    const uint64_t far_due = rows_far(p, r, had.shape == shape ? &had : NULL, &far, &all_far);
    r->far_none = r->far_now == NULL || far.fars == 0u;
    r->far_all = all_far && p->far_all_same && far.far_now != 0u && (!r->blends || !r->far_before || far.far_before != 0u);
    const uint64_t apart_near = blended ? blended_apart(p, r, now, before, first, entities, eased) : 0u;
    if (blended) r->apart = apart_near | far.fars;
    const uint64_t moving = blended ? changed | apart_near : eased;
    *part = (struct purr_packet_part){.shape = shape, .now = from, .before = was, .changed = changed, .moving = moving, .eased = eased, .alpha = alpha,
                                      .tags = far.tags, .far_now = far.far_now, .far_before = far.far_before, .fars = far.fars, .far_changed = far.far_changed};
    if (had.shape == shape) {
        if (all_far && far.tags && had.tags == far.tags) {
            r->due = far_due | eased | had.eased;
        } else {
            const uint64_t others = had.now == from ? 0u : next_tick ? changed : UINT64_MAX;
            // (What's written though nothing moves is written again: only a correction's row, or one by itself, goes on so)
            const bool again = same_ticks && had.alpha == alpha && p->slots_same && p->slots_were_same;
            r->due = others | far_due | (again ? eased | had.eased : moving | had.moving);
        }
    }
    p->section_same &= !r->due;
}

bool purr_packet_rows_run(purr_packet_rows *r, uint32_t *k, uint32_t *place)
{
    const uint32_t holes = r->now->holes ? r->now->chunk_holes[r->chunk] : 0u, step = 1u << r->shift;
    uint32_t at = r->to, passed = 0;
    if (!r->due && !at) {
        passed = r->count - holes;
        at = r->count;
    }
    const purr_entity *const entities = purr_table_column(r->now, r->columns, r->chunk, 0);
    while (at < r->count && !(r->due >> (at >> r->shift) & 1u)) {
        const uint32_t end = r->count - at < step ? r->count : at + step;
        passed += end - at;
        for (uint32_t i = at; holes && i < end; i++) passed -= purr_row_gone(&entities[i]);
        at = end;
    }
    *k += passed;
    *place += passed;
    r->from = at;
    const uint64_t apart = at < r->count ? r->apart >> (at >> r->shift) & 1u : 0u;
    r->paired = !apart;
    while (at < r->count && r->due >> (at >> r->shift) & 1u && (r->apart >> (at >> r->shift) & 1u) == apart) {
        at = r->count - at < step ? r->count : at + step;
    }
    r->to = at;
    return r->from < at;
}

void purr_packet_section_said(purr_packet *p)
{
    const uint32_t at = p->said_count++;
    p->said = grown(p->said, &p->said_capacity, at + 1u, sizeof *p->said);
    struct purr_packet_said *const said = &p->said[at];
    if (!p->section_same || at >= p->said_last || said->from != p->section_from) said->stamp = next_stamp(p);
    said->from = p->section_from;
    said->whole = 0;
    put_u32(p->bytes + p->section_at + 20u, said->stamp);
}

bool purr_packet_section_kept(purr_packet *p, const uint32_t type, const uint64_t whole)
{
    const uint32_t start = (p->size + 7u) & ~7u;
    if (!whole || p->said_count >= p->said_last) return false;
    const struct purr_packet_said *const said = &p->said[p->said_count];
    if (said->whole != purr_packet_from(whole, type) || said->at != start) return false;
    memset(p->bytes + p->size, 0, start - p->size);
    p->size = start + said->size;
    p->sections++;
    p->said_count++;
    return true;
}

void purr_packet_section_whole(purr_packet *p, const uint32_t type, const uint64_t whole)
{
    const uint32_t at = p->said_count++;
    p->said = grown(p->said, &p->said_capacity, at + 1u, sizeof *p->said);
    p->said[at] = (struct purr_packet_said){.whole = purr_packet_from(whole, type), .stamp = next_stamp(p), .at = p->section_at,
                                            .size = p->size - p->section_at};
    put_u32(p->bytes + p->section_at + 20u, p->said[at].stamp);
}

void purr_packet_entities_placed(purr_packet *p, const uint32_t count)
{
    p->unplaced = count;
}

// The map of the entities purr_packet_entities_placed spoke of, from their rows, with room made for them once
static void place_entities(purr_packet *p)
{
    const uint32_t count = p->unplaced;
    p->unplaced = 0;
    uint64_t wanted = p->entity_place_capacity ? p->entity_place_capacity : 64u;
    while (((uint64_t)p->entity_place_count + count + 1u) * 2u >= wanted) wanted *= 2u;
    if (wanted > p->entity_place_capacity) {
        if (wanted > UINT32_MAX || wanted > SIZE_MAX / sizeof *p->entity_places) purr_out_of_memory();
        struct purr_packet_entity_entry *next = purr_alloc_zeroed((size_t)wanted, sizeof *next);
        for (uint32_t i = 0; i < p->entity_place_capacity; i++) {
            const struct purr_packet_entity_entry *had = &p->entity_places[i];
            if (!purr_entity_is_null(had->key)) packet_entity_put(next, (uint32_t)wanted, had->key, had->place);
        }
        free(p->entity_places);
        p->entity_places = next;
        p->entity_place_capacity = (uint32_t)wanted;
    }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t row[4];
        memcpy(row, p->bytes + PURR_PACKET_HEADER + (size_t)i * PURR_PACKET_ENTITY, sizeof row);
        const purr_entity entity = {(uint64_t)row[0] | (uint64_t)row[1] << 32, (uint64_t)row[2] | (uint64_t)row[3] << 32};
        places_put(&p->entity_places, &p->entity_place_capacity, &p->entity_place_count, entity, i);
    }
}

uint32_t purr_packet_find_entity(purr_packet *p, const purr_entity entity)
{
    if (purr_entity_is_null(entity)) return PURR_PACKET_NONE;
    if (p->unplaced) place_entities(p);
    return places_find(p->entity_places, p->entity_place_capacity, entity);
}

void purr_packet_entity_place(purr_packet *p, const purr_entity entity, const uint32_t place)
{
    places_put(&p->entity_places, &p->entity_place_capacity, &p->entity_place_count, entity, place);
}

uint32_t purr_packet_find_local(const purr_packet *p, const purr_entity entity)
{
    return places_find(p->local_places, p->local_place_capacity, entity);
}

void purr_packet_local_place(purr_packet *p, const purr_entity entity, const uint32_t place)
{
    places_put(&p->local_places, &p->local_place_capacity, &p->local_place_count, entity, place);
}

void purr_packet_end(purr_packet *p, const uint64_t hash, const bool in_match, const uint32_t tick, const uint32_t verified_tick,
                     const float alpha, const uint32_t entities)
{
    if (p->entry_count) {
        const uint64_t bytes = (uint64_t)p->entry_count * 8u + p->text_size;
        if (bytes > UINT32_MAX / 2u) purr_out_of_memory();
        uint8_t *header = purr_packet_grow(p, PURR_PACKET_SECTION + (uint32_t)bytes, true);
        put_u32(header, PURR_PACKET_STRINGS);
        put_u32(header + 8, p->entry_count);
        put_u32(header + 12, 8u);
        put_u32(header + 16, (uint32_t)bytes);
        memcpy(header + PURR_PACKET_SECTION, p->entries, (size_t)p->entry_count * 8u);
        memcpy(header + PURR_PACKET_SECTION + (size_t)p->entry_count * 8u, p->text, p->text_size);
        p->sections++;
    }
    uint8_t *h = p->bytes;
    put_u32(h, PURR_PACKET_MAGIC);
    put_u32(h + 4, PURR_PACKET_VERSION);
    memcpy(h + 8, &hash, sizeof hash);
    put_u32(h + 16, p->size);
    put_u32(h + 20, in_match ? 1u : 0u);
    put_u32(h + 24, tick);
    put_u32(h + 28, verified_tick);
    memcpy(h + 32, &alpha, sizeof alpha);
    put_u32(h + 36, entities);
    put_u32(h + 40, p->sections);
    if (p->entities_said && !p->entities_stamp) p->entities_stamp = next_stamp(p);
    // (This machine's local entities come after the match's, and nothing says theirs are the same)
    put_u32(h + 44, p->entities_said && entities == p->entities_count ? p->entities_stamp : 0u);
}

void purr_packet_free(purr_packet *p)
{
    free(p->bytes);
    free(p->text);
    free(p->entries);
    free(p->entity_places);
    free(p->local_places);
    free(p->place_of_slot);
    free(p->slot_of_place);
    free(p->slot_hint);
    free(p->slot_page_same);
    free(p->far_page_same);
    free(p->parts);
    free(p->said);
    free(p->live);
    free(p->children);
    free(p->holds);
    free(p->fills);
    free(p->eased_places);
    *p = (purr_packet){.stamp = p->stamp};
}

// ---------------------------------------------------------------------------
// The events a machine heard

#define HEARD_AGAIN 0u // In a kept record where a packet's says the entity's place: it's asked for again. Else PURR_PACKET_NONE

static void heard_empty(purr_packet_heard *h)
{
    purr_packet *k = &h->kept;
    k->size = k->text_size = k->entry_count = k->entry_spare = 0;
    k->entry_limit = k->entry_capacity;
    h->count = h->packed = h->taken = 0;
    h->again = false;
}

// Where the text of the record at `at` begins, or past the last one where all of it ends
static uint32_t heard_text(const purr_packet *k, const uint32_t at)
{
    return at < k->size ? get_u32(k->bytes + at + 36) : k->text_size;
}

static void entry_let_go(purr_packet *k, const uint32_t i)
{
    k->entries[(size_t)i * 2u] = k->entry_spare;
    k->entries[(size_t)i * 2u + 1u] = 0;
    k->entry_spare = i + 1u;
    k->entry_limit = 0;
}

// ...where some of those taken stay: of the first `gone`, `at` bytes, those asked for again, then all the others. How many
// of the first do. Their text moves together, each event's as a whole, and an entry finds where its own went by where it is.
static uint32_t heard_stay(purr_packet_heard *h, const uint32_t gone, const uint32_t at)
{
    typedef struct run { uint32_t from, to, end; } run; // Text that stays, side by side, and where it goes
    purr_packet *k = &h->kept;
    run *runs = purr_alloc((size_t)(gone + 1u) * sizeof *runs);
    uint32_t size = 0, text = 0, stay = 0, count = 0;
    for (uint32_t i = 0, bytes, end; i < k->size; i += bytes) {
        const uint32_t from = heard_text(k, i);
        bytes = get_u32(k->bytes + i);
        end = heard_text(k, i + bytes);
        if (i < at && get_u32(k->bytes + i + 32) != HEARD_AGAIN) continue;
        if (count && runs[count - 1u].end == from) runs[count - 1u].end = end;
        else runs[count++] = (run){from, text, end};
        memmove(k->text + text, k->text + from, end - from);
        memmove(k->bytes + size, k->bytes + i, bytes);
        put_u32(k->bytes + size + 36, text);
        if (i < at) {
            put_u32(k->bytes + size + 8, get_u32(k->bytes + size + 8) | PURR_PACKET_EVENT_AGAIN);
            put_u32(k->bytes + size + 32, PURR_PACKET_NONE);
            stay++;
        }
        text += end - from;
        size += bytes;
    }
    for (uint32_t i = 0; i < k->entry_count; i++) {
        uint32_t *entry = k->entries + (size_t)i * 2u;
        if (!entry[1]) continue; // Free already
        uint32_t low = 0, high = count; // The last run that begins no later
        while (low < high) {
            const uint32_t middle = low + (high - low) / 2u;
            if (runs[middle].from <= entry[0]) low = middle + 1u;
            else high = middle;
        }
        if (low && entry[0] < runs[low - 1u].end) entry[0] += runs[low - 1u].to - runs[low - 1u].from;
        else entry_let_go(k, i);
    }
    free(runs);
    k->size = size;
    k->text_size = text;
    return stay;
}

// Those taken go, but what's asked for again, and of the others a packet has had already the oldest, down to the limit.
// What's left keeps its handles: an entry of what went is free for what's heard next.
static void heard_trim(purr_packet_heard *h)
{
    purr_packet *k = &h->kept;
    uint32_t at = 0, gone = 0;
    while (gone < h->taken || (gone < h->packed && (h->count - gone > PURR_HEARD_KEPT
                                || (uint64_t)(k->size - at) + (k->text_size - heard_text(k, at)) > PURR_HEARD_KEPT_BYTES))) {
        at += get_u32(k->bytes + at);
        gone++;
    }
    if (!gone) return;
    const uint32_t stay = h->again ? heard_stay(h, gone, at) : 0u, text = h->again ? 0u : heard_text(k, at);
    if (!h->again) {
        k->size -= at;
        memmove(k->bytes, k->bytes + at, k->size);
    }
    if (text) {
        k->text_size -= text;
        memmove(k->text, k->text + text, k->text_size);
        for (uint32_t i = 0; i < k->size; i += get_u32(k->bytes + i)) put_u32(k->bytes + i + 36, get_u32(k->bytes + i + 36) - text);
        for (uint32_t i = 0; i < k->entry_count; i++) {
            uint32_t *entry = k->entries + (size_t)i * 2u;
            if (!entry[1]) continue; // Free already
            if (entry[0] >= text) {
                entry[0] -= text;
                continue;
            }
            entry_let_go(k, i);
        }
    }
    h->count -= gone - stay;
    h->packed -= gone - stay;
    h->dropped += gone - h->taken;
    h->taken = 0;
    h->again = false;
}

bool purr_packet_hears(purr_packet_heard *h, const uint32_t type)
{
    if (h->taken == h->count && !h->again) heard_empty(h); // The common one, with nothing to move
    if (h->wanted && type < h->wanted_types && !(h->wanted[type >> 6] >> (type & 63u) & 1u)) return false;
    align_text(&h->kept);
    h->from = h->kept.text_size;
    return true;
}

void purr_packet_hear(purr_packet_heard *h, const uint32_t type, const bool verified, const purr_entity target, const uint32_t tick,
                      const void *value, const uint32_t size)
{
    const uint32_t bytes = PURR_PACKET_EVENT + ((size + 7u) & ~7u);
    const uint32_t head[10] = {bytes, type, verified ? PURR_HEARD_VERIFIED : PURR_HEARD_PREDICTED, tick,
                               (uint32_t)target.birth, (uint32_t)(target.birth >> 32), (uint32_t)target.lineage,
                               (uint32_t)(target.lineage >> 32), PURR_PACKET_NONE, h->from};
    uint8_t *at = purr_packet_grow(&h->kept, bytes, true);
    memcpy(at, head, sizeof head);
    memcpy(at + PURR_PACKET_EVENT, value, size);
    h->count++;
}

void purr_packet_heard_begin(purr_packet_heard *h, const purr_packet *out, const bool in_match)
{
    if (out->unheard) return;
    h->wanted = out->wanted;
    h->wanted_types = out->wanted_types;
    if (!in_match || (h->taken == h->count && !h->again && !out->again)) heard_empty(h);
    else if (!out->again) heard_trim(h);
}

void purr_packet_heard_strings(const purr_packet_heard *h, purr_packet *out)
{
    const purr_packet *k = &h->kept;
    if (out->unheard) return;
    if (k->text_size) {
        if (!room(&out->text, &out->text_capacity, 0, k->text_size)) purr_out_of_memory();
        memcpy(out->text, k->text, k->text_size);
        out->text_size = k->text_size;
    }
    for (uint32_t i = 0; i < k->entry_count; i++) {
        const uint32_t *entry = k->entries + (size_t)i * 2u;
        add_entry(out, entry[1] ? entry[0] : 0u, entry[1]); // A free one is there too: those after it are at their places
    }
}

void purr_packet_heard_write(purr_packet_heard *h, purr_packet *out, const purr_entities *entities)
{
    if (out->unheard || !h->count) return;
    const uint32_t size = h->kept.size;
    const uint32_t section[6] = {PURR_PACKET_EVENTS, 0u, h->count, 0u, size, 0u};
    uint8_t *records = purr_packet_grow(out, PURR_PACKET_SECTION + size, true);
    memcpy(records, section, sizeof section);
    out->sections++;
    records += PURR_PACKET_SECTION;
    memcpy(records, h->kept.bytes, size);
    for (uint32_t at = 0; at < size; at += get_u32(records + at)) {
        purr_entity target;
        memcpy(&target, records + at + 16, sizeof target);
        put_u32(records + at + 32, entities ? purr_packet_slot_place(out, purr_entity_slot_index(entities, target))
                                            : purr_packet_find_entity(out, target));
        put_u32(records + at + 36, 0u);
    }
    h->packed = h->count;
}

uint32_t purr_packet_heard_taken(purr_packet_heard *h)
{
    const uint32_t dropped = h->dropped;
    h->dropped = 0;
    h->taken = h->packed;
    return dropped;
}

void purr_packet_heard_again(purr_packet_heard *h, const uint32_t *events, const uint32_t count)
{
    uint32_t next = 0;
    for (uint32_t at = 0, i = 0; next < count && i < h->taken; at += get_u32(h->kept.bytes + at), i++) {
        if (events[next] != i) continue;
        put_u32(h->kept.bytes + at + 32, HEARD_AGAIN);
        h->again = true;
        next++;
    }
}

// ---------------------------------------------------------------------------
// The schema: the layout's types (purr/layout.h), and what the game said of
// them for another program, as JSON.

typedef struct json {
    char *bytes;
    uint32_t size, capacity;
} json;

static void put(json *j, const char *text, const size_t n)
{
    if ((uint64_t)j->size + n + 1u > UINT32_MAX / 2u) purr_out_of_memory();
    if (j->size + n + 1u > j->capacity) {
        uint32_t grown = j->capacity ? j->capacity : 4096u;
        while (grown < j->size + n + 1u) grown *= 2u;
        j->bytes = purr_realloc(j->bytes, j->capacity, grown);
        j->capacity = grown;
    }
    memcpy(j->bytes + j->size, text, n);
    j->size += (uint32_t)n;
    j->bytes[j->size] = '\0';
}

static void putf(json *j, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void putf(json *j, const char *format, ...)
{
    char line[512];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (n > 0) put(j, line, (size_t)n < sizeof line ? (size_t)n : sizeof line - 1u);
}

static void put_string(json *j, const char *text)
{
    put(j, "\"", 1);
    for (const char *c = text ? text : ""; *c; c++) {
        if (*c == '"' || *c == '\\') {
            const char escaped[2] = {'\\', *c};
            put(j, escaped, 2);
        } else if ((unsigned char)*c < 32u) {
            putf(j, "\\u%04x", (unsigned)(unsigned char)*c);
        } else {
            put(j, c, 1);
        }
    }
    put(j, "\"", 1);
}

static bool listed(const int32_t *items, const uint32_t count, const int32_t type, uint32_t *at)
{
    for (uint32_t i = 0; items && i < count; i++) {
        if (items[i] == type) {
            if (at) *at = i;
            return true;
        }
    }
    return false;
}

// By purr_shape_kind: what a shape's own `kind` says, and what a field's of that shape does
static const struct shape_words {
    const char *shape, *field;
} shape_words[] = {
    [PURR_SHAPE_OTHER] = {"other", "plain"},
    [PURR_SHAPE_BOOL] = {"bool", "bool"},
    [PURR_SHAPE_BYTE] = {"byte", "byte"},
    [PURR_SHAPE_CHAR] = {"char", "plain"},
    [PURR_SHAPE_INT] = {"int", "int"},
    [PURR_SHAPE_LONG] = {"long", "long"},
    [PURR_SHAPE_FLOAT] = {"float", "float"},
    [PURR_SHAPE_DOUBLE] = {"double", "double"},
    [PURR_SHAPE_QUATERNION] = {"quaternion", "plain"},
    [PURR_SHAPE_COLOR] = {"color", "plain"},
    [PURR_SHAPE_RECT] = {"rect", "plain"},
    [PURR_SHAPE_MATRIX] = {"matrix", "plain"},
    [PURR_SHAPE_DOUBLE_MATRIX] = {"doubleMatrix", "plain"},
    [PURR_SHAPE_ENUM] = {"enum", "enum"},
    [PURR_SHAPE_PREFAB] = {"prefab", "enum"},
    [PURR_SHAPE_STRUCT] = {"struct", "struct"},
    [PURR_SHAPE_OPTIONAL] = {"optional", "struct"},
    [PURR_SHAPE_TEXT] = {"text", "text"},
    [PURR_SHAPE_LIST] = {"list", "list"},
    [PURR_SHAPE_MAP] = {"map", "map"},
    [PURR_SHAPE_SET] = {"set", "map"},
    [PURR_SHAPE_GRID] = {"grid", "grid"},
    [PURR_SHAPE_ARRAY] = {"array", "plain"},
    [PURR_SHAPE_ENTITY] = {"entity", "entity"},
    [PURR_SHAPE_LOCAL_ENTITY] = {"localEntity", "entity"},
    [PURR_SHAPE_PLAYER] = {"player", "plain"},
    [PURR_SHAPE_OBJECT] = {"object", "plain"},
};

const char *purr_shape_word(const purr_shape_kind kind)
{
    return shape_words[kind].shape;
}

const purr_embed_shape *purr_shape_at(const purr_shapes *shapes, const int32_t i)
{
    return shapes && i >= 0 && (uint32_t)i < shapes->count ? &shapes->items[i] : NULL;
}

const uint16_t *purr_shapes_of(const purr_shapes *shapes, const purr_layout *layout, const int32_t type)
{
    if (!shapes || !shapes->fields || type < 0 || (uint32_t)type >= layout->type_count) return NULL;
    const uint16_t *at = shapes->fields;
    for (int32_t i = 0; i < type; i++) at += layout->types[i].field_count;
    return at;
}

static void put_shapes(json *j, const purr_embed_game *embed)
{
    put(j, ",\"shapes\":[", 11);
    for (uint32_t i = 0; embed && i < embed->shapes.count; i++) {
        const purr_embed_shape *s = &embed->shapes.items[i];
        put(j, i ? ",{\"type\":" : "{\"type\":", i ? 9 : 8);
        put_string(j, s->type);
        putf(j, ",\"kind\":\"%s\",\"dim\":%u,\"size\":%u,\"count\":%u,\"ref\":%d,\"item\":%d,\"value\":%d}", purr_shape_word(s->kind),
             (unsigned)s->dim, (unsigned)s->size, (unsigned)s->count, (int)s->ref, (int)s->item, (int)s->value);
    }
    put(j, "]", 1);
}

static bool field_accumulates(const purr_embed_game *embed, const int32_t type, const uint32_t field)
{
    for (uint32_t i = 0; embed && i < embed->accumulate_count; i++) {
        if (embed->accumulates[i].type == type && (uint32_t)embed->accumulates[i].field == field) return true;
    }
    return false;
}

// `field`: how many fields the types before it have, and then it too
static void put_type(json *j, const purr_embed_game *embed, const purr_layout_type *t, const int32_t index, const char *kind,
                     const int32_t local, const bool scene, const int32_t of, uint32_t *field)
{
    put(j, "{\"name\":", 8);
    put_string(j, t->name);
    putf(j, ",\"kind\":\"%s\",\"size\":%u,\"local\":%d", kind, (unsigned)t->size, (int)local);
    if (of >= 0) putf(j, ",\"of\":%d", (int)of); // A placement's component
    if (scene) put(j, ",\"scene\":true", 13);
    // A component's, a command's and a local singleton's (a "struct" the generated defaults know) declared defaults
    if (embed && embed->defaults && (strcmp(kind, "component") == 0 || strcmp(kind, "command") == 0 || strcmp(kind, "struct") == 0)
        && t->size > 0) {
        uint8_t *value = purr_realloc(NULL, 0, t->size);
        if (embed->defaults(index, value, t->size)) {
            put(j, ",\"defaults\":\"", 13);
            for (uint32_t i = 0; i < t->size; i++) putf(j, "%02x", (unsigned)value[i]);
            put(j, "\"", 1);
        }
        free(value);
    }
    put(j, ",\"fields\":[", 11);
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_layout_field *f = &t->fields[i];
        const int32_t shape = embed && embed->shapes.fields ? (int32_t)embed->shapes.fields[(*field)++] : -1;
        const purr_embed_shape *s = embed ? purr_shape_at(&embed->shapes, shape) : NULL;
        const purr_embed_shape *item = s && s->kind == PURR_SHAPE_LIST ? &embed->shapes.items[s->item] : NULL;
        if (i) put(j, ",", 1);
        put(j, "{\"name\":", 8);
        put_string(j, f->name);
        put(j, ",\"type\":", 8);
        put_string(j, f->type);
        putf(j, ",\"kind\":\"%s\",\"dim\":%u,\"ref\":%d,\"offset\":%u,\"size\":%u,\"element\":%u,\"shape\":%d", s ? shape_words[s->kind].field : "plain",
             (unsigned)f->dim, (int)(item ? (item->kind == PURR_SHAPE_STRUCT || item->kind == PURR_SHAPE_OPTIONAL ? item->ref : -1) : s ? s->ref : f->decl),
             (unsigned)f->offset, (unsigned)f->size, (unsigned)(item ? item->size : 0u), s ? (int)shape : -1);
        if (field_accumulates(embed, index, i)) put(j, ",\"accumulate\":true", 18);
        // An int that says what its struct is one of ([Kind]): the names of its numbers, among the enums
        if (s && s->kind == PURR_SHAPE_INT && f->kind == PURR_LAYOUT_ENUM && f->decl >= 0) putf(j, ",\"kinds\":%d", (int)f->decl);
        put(j, "}", 1);
    }
    put(j, "]}", 2);
}

static void put_names(json *j, const char *key, const char *const *names, const uint32_t count)
{
    putf(j, ",\"%s\":[", key);
    for (uint32_t i = 0; names && i < count; i++) {
        if (i) put(j, ",", 1);
        put_string(j, names[i]);
    }
    put(j, "]", 1);
}

static void put_indices(json *j, const char *key, const int32_t *items, const uint32_t count)
{
    putf(j, ",\"%s\":[", key);
    for (uint32_t i = 0; items && i < count; i++) putf(j, "%s%d", i ? "," : "", (int)items[i]);
    put(j, "]", 1);
}

// What a worker's shape has gone over: its types as the schema numbers them, and an enum as -2 less its place
typedef struct shape_reach {
    const purr_layout *layout;
    const purr_embed_game *embed;
    int32_t *items;
    uint32_t count, capacity;
    uint64_t hash;
} shape_reach;

static void shape_number(shape_reach *s, const uint32_t number)
{
    s->hash = purr_hash_more(s->hash, &number, sizeof number);
}

static void shape_text(shape_reach *s, const char *text)
{
    shape_number(s, text ? (uint32_t)strlen(text) : 0u);
    if (text) s->hash = purr_hash_more(s->hash, text, strlen(text));
}

static const purr_layout_type *shape_type(const shape_reach *s, const int32_t type)
{
    if (type < 0) return NULL;
    if ((uint32_t)type < s->layout->type_count) return &s->layout->types[type];
    const uint32_t extra = (uint32_t)type - s->layout->type_count;
    return extra < s->embed->extra_type_count ? &s->embed->extra_types[extra] : NULL;
}

// Said by the place it's gone over at, not its number in this build, which another type written before it moves
static void shape_add(shape_reach *s, const int32_t item)
{
    uint32_t at = 0;
    while (at < s->count && s->items[at] != item) at++;
    if (at == s->count) {
        if (s->count == s->capacity) {
            const uint32_t room = s->capacity ? s->capacity * 2u : 16u;
            s->items = purr_realloc(s->items, s->capacity * sizeof *s->items, room * sizeof *s->items);
            s->capacity = room;
        }
        s->items[s->count++] = item;
    }
    shape_number(s, at);
}

// How a value of the shape `shape` lies there, -1 for none, with the types and enums it's of
static void shape_value(shape_reach *s, const int32_t shape)
{
    const purr_embed_shape *v = purr_shape_at(&s->embed->shapes, shape);
    shape_number(s, v ? v->kind + 1u : 0u);
    if (!v) return;
    shape_number(s, v->size);
    shape_number(s, v->count);
    shape_number(s, v->dim);
    if (v->ref >= 0) shape_add(s, v->kind == PURR_SHAPE_ENUM || v->kind == PURR_SHAPE_PREFAB ? -2 - v->ref : v->ref);
    shape_value(s, v->item); // Each is before it in the table
    shape_value(s, v->value);
}

// Where the shapes of a type's fields begin in the game's (purr_shapes.fields)
static const uint16_t *shape_fields(const shape_reach *s, const int32_t type)
{
    if (!s->embed->shapes.fields) return NULL;
    const uint16_t *at = s->embed->shapes.fields;
    for (int32_t i = 0; i < type; i++) at += shape_type(s, i)->field_count;
    return at;
}

uint64_t purr_embed_worker_shape(const purr_layout *layout, const purr_embed_game *embed, const uint32_t worker)
{
    if (!layout || !embed || !embed->workers || worker >= embed->worker_count) return 0u;
    shape_reach s = {.layout = layout, .embed = embed, .hash = PURR_HASH_START};
    const int32_t ends[2] = {embed->workers[worker].inputs, embed->workers[worker].result};
    for (int i = 0; i < 2; i++) {
        shape_number(&s, ends[i] >= 0);
        if (ends[i] >= 0) shape_add(&s, ends[i]);
    }
    for (uint32_t i = 0; i < s.count; i++) {
        if (s.items[i] <= -2) {
            const purr_layout_enum *en = &layout->enums[-2 - s.items[i]];
            shape_text(&s, en->name);
            shape_number(&s, en->width);
            shape_number(&s, en->member_count);
            for (uint32_t k = 0; k < en->member_count; k++) {
                shape_text(&s, en->members[k].name);
                shape_number(&s, (uint32_t)en->members[k].value);
            }
            continue;
        }
        const purr_layout_type *t = shape_type(&s, s.items[i]);
        if (!t) continue;
        shape_text(&s, t->name);
        shape_number(&s, t->size);
        shape_number(&s, t->field_count);
        const uint16_t *shapes = shape_fields(&s, s.items[i]);
        for (uint32_t k = 0; k < t->field_count; k++) {
            const purr_layout_field *f = &t->fields[k];
            shape_text(&s, f->name);
            shape_text(&s, f->type);
            shape_number(&s, f->offset);
            shape_number(&s, f->size);
            shape_value(&s, shapes ? (int32_t)shapes[k] : -1);
        }
    }
    free(s.items);
    const uint64_t hash = purr_hash_end(s.hash);
    return hash ? hash : 1u;
}

// Which numbers the build gives which assets, scenes and objects (purr_layout.numberings), by their keys: two builds that say
// the same number them alike. (Not what is numbered by its own key, which no other thing moves.) 0 for a game with none
static uint64_t numbers_hash(const purr_layout *layout)
{
    shape_reach s = {.hash = PURR_HASH_START};
    bool any = false;
    for (uint32_t i = 0; i < purr_layout_numberings(layout); i++) {
        const purr_layout_numbering *n = &layout->numberings[i];
        if (n->kept || !n->count) continue;
        any = true;
        shape_text(&s, n->name);
        shape_number(&s, n->count);
        for (uint32_t k = 0; k < n->count; k++) {
            shape_number(&s, (uint32_t)n->items[k].number);
            for (const char *line = n->items[k].keys; line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
                const uint32_t length = (uint32_t)strcspn(line, "\t\n"); // Its key: what it's called may change
                shape_number(&s, length);
                s.hash = purr_hash_more(s.hash, line, length);
            }
        }
    }
    const uint64_t hash = purr_hash_end(s.hash);
    return !any ? 0u : hash ? hash : 1u;
}

uint32_t purr_schema_json(const purr_layout *layout, const purr_embed_game *embed, const uint64_t hash,
                          const uint64_t types_hash, const char *game, const uint32_t tick_rate, const purr_dev_command *dev, char *out,
                          const uint32_t capacity)
{
    if (!layout) return 0;
    json j = {0};
    putf(&j, "{\"abi\":%u,\"hash\":\"%016llX\",\"typesHash\":\"%016llX\",\"game\":", (unsigned)PURR_SCHEMA_ABI,
         (unsigned long long)hash, (unsigned long long)types_hash);
    put_string(&j, game);
    putf(&j, ",\"tickRate\":%u,", (unsigned)tick_rate);
    const uint64_t numbers = numbers_hash(layout);
    if (numbers) putf(&j, "\"numbers\":\"%016llX\",", (unsigned long long)numbers);
    put(&j, "\"types\":[", 9);
    uint32_t field = 0;
    for (uint32_t i = 0; i < layout->type_count; i++) {
        uint32_t at = 0;
        const char *kind = "struct";
        int32_t local = -1, of = -1;
        bool scene = false;
        if (embed && listed(embed->placements, embed->placement_count, (int32_t)i, &at)) {
            // A component's local placement: the local world's of it, which the packet names by the component itself
            kind = "placement";
            of = embed->placement_of[at];
        } else if (embed && listed(embed->components, embed->component_count, (int32_t)i, &at)) {
            kind = "component";
            local = embed->component_locals ? embed->component_locals[at] : -1;
            scene = embed->component_scenes && embed->component_scenes[at];
        } else if (embed && listed(embed->singletons, embed->singleton_count, (int32_t)i, &at)) {
            kind = "singleton";
            local = embed->singleton_locals ? embed->singleton_locals[at] : -1;
        } else if (embed && (listed(embed->component_locals, embed->component_count, (int32_t)i, NULL)
                             || listed(embed->singleton_locals, embed->singleton_count, (int32_t)i, NULL))) {
            kind = "local";
        }
        if (i) put(&j, ",", 1);
        put_type(&j, embed, &layout->types[i], (int32_t)i, kind, local, scene, of, &field);
    }
    for (uint32_t i = 0; embed && i < embed->extra_type_count; i++) {
        put(&j, ",", 1);
        const int32_t type = (int32_t)(layout->type_count + i);
        bool event = false, work = false;
        for (uint32_t k = 0; embed->events && k < embed->event_count; k++) event |= embed->events[k].type == type;
        for (uint32_t k = 0; embed->workers && k < embed->worker_count; k++) {
            work |= embed->workers[k].inputs == type || embed->workers[k].result == type;
        }
        put_type(&j, embed, &embed->extra_types[i], type, work ? "work" : event ? "event" : "command", -1, false, -1, &field);
    }
    put(&j, "]", 1);
    put_shapes(&j, embed);
    put(&j, ",\"enums\":[", 10);
    for (uint32_t i = 0; i < layout->enum_count; i++) {
        const purr_layout_enum *en = &layout->enums[i];
        if (i) put(&j, ",", 1);
        put(&j, "{\"name\":", 8);
        put_string(&j, en->name);
        putf(&j, ",\"size\":%u,\"members\":[", (unsigned)(embed && embed->enum_sizes ? embed->enum_sizes[i] : 4u));
        for (uint32_t k = 0; k < en->member_count; k++) {
            if (k) put(&j, ",", 1);
            put_string(&j, en->members[k].name);
        }
        put(&j, "],\"values\":[", 12);
        for (uint32_t k = 0; k < en->member_count; k++) putf(&j, "%s%d", k ? "," : "", (int)en->members[k].value);
        put(&j, "]}", 2);
    }
    put(&j, "]", 1);
    put_indices(&j, "components", embed ? embed->components : NULL, embed ? embed->component_count : 0);
    put_indices(&j, "singletons", embed ? embed->singletons : NULL, embed ? embed->singleton_count : 0);
    putf(&j, ",\"input\":%d,\"inputs\":[", (int)(layout->match.input)); // The type of what a player sends, -1 for none
    for (uint32_t i = 0; embed && i < embed->input_count; i++) putf(&j, "%s%d", i ? "," : "", (int)embed->inputs[i]); // ...and those a program sets
    put(&j, "]", 1);
    put(&j, ",\"commands\":[", 13);
    for (uint32_t i = 0; embed && i < embed->command_count; i++) {
        if (i) put(&j, ",", 1);
        put(&j, "{\"name\":", 8);
        put_string(&j, embed->commands[i].name);
        if (dev && dev[i].dev)
            putf(&j, ",\"devTarget\":%d,\"owned\":%s", (int)dev[i].target, dev[i].owned ? "true" : "false");
        putf(&j, ",\"type\":%d}", (int)embed->commands[i].type);
    }
    put(&j, "]", 1);
    put(&j, ",\"events\":[", 11);
    for (uint32_t i = 0; embed && embed->events && i < embed->event_count; i++) {
        if (i) put(&j, ",", 1);
        put(&j, "{\"name\":", 8);
        put_string(&j, embed->events[i].name);
        putf(&j, ",\"type\":%d}", (int)embed->events[i].type);
    }
    put(&j, "]", 1);
    put(&j, ",\"workers\":[", 12);
    for (uint32_t i = 0; embed && embed->workers && i < embed->worker_count; i++) {
        if (i) put(&j, ",", 1);
        put(&j, "{\"name\":", 8);
        put_string(&j, embed->workers[i].name);
        putf(&j, ",\"inputs\":%d,\"result\":%d,\"shape\":\"%016llX\"}", (int)embed->workers[i].inputs, (int)embed->workers[i].result,
             (unsigned long long)purr_embed_worker_shape(layout, embed, i));
    }
    put(&j, "]", 1);
    put_names(&j, "prefabs", embed ? embed->prefabs : NULL, embed ? embed->prefab_count : 0);
    put_names(&j, "scenes", embed ? embed->scenes : NULL, embed ? embed->scene_count : 0);
    put(&j, "}", 1);
    const uint32_t size = j.size;
    if (out && capacity) {
        const uint32_t n = size < capacity - 1u ? size : capacity - 1u;
        memcpy(out, j.bytes, n);
        out[n] = '\0';
    }
    free(j.bytes);
    return size;
}

// How many of the others an element that's not where it was is looked for among: past them it's a new one, so that a long list
// given whole with nothing as it was takes no time that grows with its square
#define PAIRS_LOOKED 256

void purr_embed_pairs(int32_t *at, const int32_t count, const int32_t had, const purr_embed_same_fn same, const void *of)
{
    if (count <= 0) return;
    int32_t front = 0, back = 0;
    while (front < count && front < had && same(of, front, front)) front++;
    while (back < count - front && back < had - front && same(of, had - 1 - back, count - 1 - back)) back++;
    const uint64_t mark = purr_scratch_mark();
    const int32_t end = had - back, last = count - back;
    uint8_t *const taken = purr_scratch_memory((size_t)(had > 0 ? had : 1));
    memset(taken, 0, (size_t)(had > 0 ? had : 1));
    for (int32_t n = 0; n < count; n++) at[n] = n < front ? n : n >= last ? had - count + n : -1;
    int32_t next = front; // The one after the last that was found
    for (int32_t n = front; n < last; n++) {
        const int32_t rest = end - front;
        for (int32_t k = 0; k < rest && k < PAIRS_LOOKED; k++) {
            const int32_t i = front + (next - front + k) % rest;
            if (taken[i] || !same(of, i, n)) continue;
            at[n] = i;
            taken[i] = 1;
            next = i + 1 < end ? i + 1 : front;
            break;
        }
    }
    for (int32_t n = front; n < last; n++) {
        if (at[n] >= 0) continue;
        const int32_t after = n > 0 && at[n - 1] >= 0 ? at[n - 1] + 1 : n == 0 ? 0 : -1;
        const int32_t before = n + 1 < count && at[n + 1] >= 0 ? at[n + 1] - 1 : -1;
        const int32_t i = after >= front && after < end && !taken[after] ? after : before;
        if (i < front || i >= end || taken[i]) continue;
        at[n] = i;
        taken[i] = 1;
    }
    purr_scratch_reset(mark);
}

typedef uint32_t packet_lanes4 __attribute__((vector_size(16)));

static inline packet_lanes4 packet_load4(const uint8_t *p)
{
    packet_lanes4 v;
    memcpy(&v, p, sizeof v);
    return v;
}

void purr_packet_gather_rows4(const uint8_t *const *restrict lanes, const uint32_t from, const uint32_t count,
                              const uint32_t lane_count, const uint32_t place, uint32_t *restrict rows,
                              uint8_t *restrict values)
{
    for (uint32_t i = 0; i < count; i++) rows[i] = place + i;
    const size_t stride = (size_t)lane_count * 4u;
    const size_t base = (size_t)from * 4u;
    // Tile 16 rows at a time (one 64-byte cache line per lane) so `values` stays in L1 across lane passes.
    for (uint32_t i0 = 0; i0 < count; i0 += 16u) {
        const uint32_t tile = count - i0 < 16u ? count - i0 : 16u;
        uint8_t *const tile_dst = values + (size_t)i0 * stride;
        const size_t tile_base = base + (size_t)i0 * 4u;
        uint32_t k = 0;
        for (; k + 4u <= lane_count; k += 4u) {
            const uint8_t *const s0 = lanes[k] + tile_base;
            const uint8_t *const s1 = lanes[k + 1u] + tile_base;
            const uint8_t *const s2 = lanes[k + 2u] + tile_base;
            const uint8_t *const s3 = lanes[k + 3u] + tile_base;
            uint8_t *dst = tile_dst + (size_t)k * 4u;
            uint32_t i = 0;
            for (; i + 4u <= tile; i += 4u, dst += stride * 4u) {
                const size_t off = (size_t)i * 4u;
                const packet_lanes4 a = packet_load4(s0 + off);
                const packet_lanes4 b = packet_load4(s1 + off);
                const packet_lanes4 c = packet_load4(s2 + off);
                const packet_lanes4 d = packet_load4(s3 + off);
                const packet_lanes4 ab = __builtin_shufflevector(a, b, 0, 4, 1, 5);
                const packet_lanes4 cd = __builtin_shufflevector(c, d, 0, 4, 1, 5);
                const packet_lanes4 ab2 = __builtin_shufflevector(a, b, 2, 6, 3, 7);
                const packet_lanes4 cd2 = __builtin_shufflevector(c, d, 2, 6, 3, 7);
                const packet_lanes4 r0 = __builtin_shufflevector(ab, cd, 0, 1, 4, 5);
                const packet_lanes4 r1 = __builtin_shufflevector(ab, cd, 2, 3, 6, 7);
                const packet_lanes4 r2 = __builtin_shufflevector(ab2, cd2, 0, 1, 4, 5);
                const packet_lanes4 r3 = __builtin_shufflevector(ab2, cd2, 2, 3, 6, 7);
                memcpy(dst, &r0, 16u);
                memcpy(dst + stride, &r1, 16u);
                memcpy(dst + stride * 2u, &r2, 16u);
                memcpy(dst + stride * 3u, &r3, 16u);
            }
            for (; i < tile; i++, dst += stride) {
                const size_t off = (size_t)i * 4u;
                memcpy(dst, s0 + off, 4u);
                memcpy(dst + 4u, s1 + off, 4u);
                memcpy(dst + 8u, s2 + off, 4u);
                memcpy(dst + 12u, s3 + off, 4u);
            }
        }
        for (; k < lane_count; k++) {
            const uint8_t *const s = lanes[k] + tile_base;
            uint8_t *dst = tile_dst + (size_t)k * 4u;
            for (uint32_t i = 0; i < tile; i++, dst += stride) memcpy(dst, s + (size_t)i * 4u, 4u);
        }
    }
}
