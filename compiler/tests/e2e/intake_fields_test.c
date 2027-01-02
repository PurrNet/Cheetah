// The intake check (purr/intake.h), with intake_fields.purr's world:
// - Every field that holds a handle, each given in turn a handle past its heap's places, a free block's, another
//   field's, a block of the wrong kind, a scratch handle, one past the pack, one of the other world's and a block's
//   whose header isn't its own: purr_world_unpack and purr_local_unpack must refuse each, for that reason.
// - Each of a value's own refusals, reached by a grid's directory, record or chunk, a list's header, directory or
//   chunk, a map's entries, index or counts, or a free block, forged in the world; and a grid and a list of the
//   pack's that go past it. A refusal nothing reaches is how a table by chunk whose count of chunks wrapped round to
//   its slots got through.
// - Many ticks of a world that takes and lets go of blocks of every kind, taken back in each tick whole, as a delta
//   against the tick before and as one against nothing.
// - A client sent a world with a forged handle, as it joins and as it is put right, which goes on once a good one
//   comes.
//
// The fields are found from the world's bytes, not from purrc's walk. Each block its heaps hold out is named by a
// handle, and each handle is looked for in the packed bytes, where it must be found once. A table's are laid out row
// by row first, as a component's fields are columns of four bytes there (its lanes), and a handle two of them. A
// field the walk leaves out is found all the same, and its forged handles are taken in, which fails the test.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/intake.h"
#include "purr/pack.h"
#include "purr_test.h"

#define MAX_HEAPS 256u
#define MAX_BLOCKS 16384u
#define MAX_IDS 64u

static bool same(const void *a, const void *b);

// ---------------------------------------------------------------------------
// A world as the test takes it apart: the match's, or the local state's, by the same steps

typedef struct side {
    const char *name;
    uint32_t world; // PURR_IN_MATCH or PURR_IN_LOCAL
    void *w;
    void *scratch; // Where forged bytes are taken in
    uint32_t (*pack)(const void *w, uint8_t *out, uint32_t capacity);
    bool (*unpack)(void *w, const uint8_t *data, uint32_t size);
    void (*release)(void *w);
    purr_heaps *(*heaps)(void *w);
    bool (*intake)(const void *w, purr_intake_counts *counts);
    void (*lay)(const struct side *s); // Its packed bytes as rows (below)
} side;

static uint32_t world_pack(const void *w, uint8_t *out, const uint32_t capacity) { return purr_world_pack(w, out, capacity); }
static bool world_unpack(void *w, const uint8_t *data, const uint32_t size) { return purr_world_unpack(w, data, size); }
static void world_release(void *w) { purr_world_free(w); }
static purr_heaps *world_heaps(void *w) { return &((purr_world *)w)->heap; }
static bool world_intake(const void *w, purr_intake_counts *counts) { return purr_world_intake(w, counts); }
static uint32_t local_pack(const void *w, uint8_t *out, const uint32_t capacity) { return purr_local_pack(w, out, capacity); }
static bool local_unpack(void *w, const uint8_t *data, const uint32_t size) { return purr_local_unpack(w, data, size); }
static void local_release(void *w) { purr_local_free(w); }
static purr_heaps *local_heaps(void *w) { return &((purr_local *)w)->heap; }
static bool local_intake(const void *w, purr_intake_counts *counts) { return purr_local_intake(w, counts); }

enum { TEXT, LIST, GRID, KINDS };
static const char *const kind_names[KINDS] = {"text", "list", "grid"};

typedef struct heap_at {
    purr_heap *h;
    uint32_t id, run;
} heap_at;

typedef struct block {
    uint32_t heap; // In `heaps`
    uint64_t offset;
    uint32_t size_class;
    purr_handle handle;
    uint32_t kind;
    uint32_t found; // Times its handle is in the bytes
    uint32_t at;    // ...where the first is
    bool chunk;     // Named by its grid's or its list's offset, not by a handle
    bool extra;     // The test's own, which nothing names
} block;

// The blocks the test adds to the heap of each id, named by nothing: a world with them is a good one
typedef struct extras {
    uint32_t id;
    uint64_t free_block, text_block, list_block, kept, misheaded;
} extras;

typedef struct taken {
    heap_at heaps[MAX_HEAPS];
    uint32_t heap_count;
    block blocks[MAX_BLOCKS];
    uint32_t count;
    extras ids[MAX_IDS];
    uint32_t id_count;
    uint8_t *bytes;
    uint32_t size;
    // The bytes with each table's rows side by side, a row's columns after one another, and where each of its bytes
    // is in `bytes`
    uint8_t *image;
    uint32_t *map;
    uint32_t laid;
} taken;

static taken t;

static uint32_t where_of(const side *s, const uint32_t id, const uint32_t run)
{
    return PURR_WHERE(s->world, id) | run << PURR_WHERE_RUN_SHIFT;
}

// Every heap of a world's that has places: each owner's, and its runs' (never made here)
static void find_heaps(purr_heaps *hs)
{
    t.heap_count = 0;
    purr_heap *all = hs->all;
    for (uint32_t s = 0; all && s < purr_heap_count; s++) {
        for (uint32_t r = 0; r < PURR_HEAP_RUNS; r++) {
            purr_heap *h = r == 0 ? &all[s] : all[s].runs ? &all[s].runs[r - 1u] : NULL;
            if (!h || !h->pages) continue;
            PURR_REQUIRE(t.heap_count < MAX_HEAPS);
            t.heaps[t.heap_count++] = (heap_at){h, purr_heap_ids[s], r};
        }
    }
}

// Two blocks of each owner's first heap let go of and kept as no field's, a text and a list no field names, and a
// block whose header says another size than its own
static void add_extras(const side *s)
{
    purr_heaps *hs = s->heaps(s->w);
    t.id_count = 0;
    for (uint32_t slot = 0; slot < purr_heap_count; slot++) {
        const uint32_t id = purr_heap_ids[slot];
        purr_heap *h = purr_heaps_of(hs, id);
        PURR_REQUIRE(t.id_count < MAX_IDS);
        extras *e = &t.ids[t.id_count++];
        e->id = id;
        // A text of two characters in four bytes: as a list, more elements than it has room for
        e->text_block = purr_heap_alloc(h, 8);
        purr_block *text = purr_heap_write(h, e->text_block);
        text->a = 4;
        text->b = 2;
        memcpy(text + 1, "\xc3\xa9\xc3\xa9", 5);
        // A list of three ints: as text, bytes with no zero after them
        e->list_block = purr_heap_alloc(h, 16);
        purr_block *list = purr_heap_write(h, e->list_block);
        list->a = 3;
        list->b = 4;
        const int32_t values[4] = {0x41414141, 2, 3, 0};
        memcpy(list + 1, values, sizeof values);
        // A block of 32 bytes whose header says 128, as a chunk's cells can (a block handed out has its header read
        // only as it's freed, and a chunk gets its own back first)
        e->misheaded = purr_heap_alloc(h, 8);
        purr_block *misheaded = purr_heap_write(h, e->misheaded);
        PURR_REQUIRE(purr_block_class(misheaded) == 1u);
        misheaded->link = purr_block_link(3u, 0);
        // ...and last, so nothing takes it again: a block let go of, beside one kept
        e->free_block = purr_heap_alloc(h, 8);
        e->kept = purr_heap_alloc(h, 8);
        purr_heap_release(h, e->free_block);
        purr_heap_flush(h);
    }
}

static const extras *extras_of(const uint32_t id)
{
    for (uint32_t i = 0; i < t.id_count; i++) {
        if (t.ids[i].id == id) return &t.ids[i];
    }
    return NULL;
}

static const purr_block *block_of(const block *b)
{
    return purr_heap_block(t.heaps[b->heap].h, b->offset);
}

// What a block holds, as the test's game makes them: its text starts with "t:", its grids are 40 by 24 (by 16), 200
// by 100, or 40 wide and open along y
static uint32_t kind_of(const block *b)
{
    const purr_block *k = block_of(b);
    const uint64_t room = ((uint64_t)16 << b->size_class) - sizeof(purr_block);
    if (k->a < room && room >= 2 && memcmp(k + 1, "t:", 2) == 0) return TEXT;
    const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(k + 1);
    const int32_t *n = d->size;
    if (room >= sizeof *d && d->dims == 2 && n[2] == 0 && ((n[0] == 40 && (n[1] == 24 || n[1] == 0)) || (n[0] == 200 && n[1] == 100))) return GRID;
    if (room >= sizeof *d && d->dims == 3 && n[0] == 40 && n[1] == 24 && n[2] == 16) return GRID;
    return LIST;
}

static uint32_t block_at(const uint32_t heap, const uint64_t offset)
{
    for (uint32_t i = 0; i < t.count; i++) {
        if (t.blocks[i].heap == heap && t.blocks[i].offset == offset) return i;
    }
    return UINT32_MAX;
}

// Every block each heap has out, as the heap says (purr_heap_handed_out goes through a page's free blocks)
static void find_blocks(const side *s)
{
    t.count = 0;
    for (uint32_t k = 0; k < t.heap_count; k++) {
        const purr_heap *h = t.heaps[k].h;
        PURR_REQUIRE(h->pending == 0); // Between ticks, nothing waits to be freed
        for (uint32_t p = 1; p < h->pages; p++) {
            const purr_heap_place pl = h->place[p];
            if (pl.kind >= 1u && pl.kind <= PURR_HEAP_SMALL) {
                const uint32_t c = pl.kind - 1u;
                for (uint32_t i = 0; i < pl.made; i++) {
                    const uint64_t offset = (uint64_t)p << PURR_HEAP_PAGE_SHIFT | (uint64_t)i << (c + 4u);
                    if (!purr_heap_handed_out(h, offset, c)) continue;
                    PURR_REQUIRE(t.count < MAX_BLOCKS);
                    t.blocks[t.count++] = (block){.heap = k, .offset = offset, .size_class = c};
                }
            } else if (pl.kind == PURR_PLACE_BLOCK) {
                PURR_REQUIRE(t.count < MAX_BLOCKS);
                t.blocks[t.count++] = (block){.heap = k, .offset = (uint64_t)p << PURR_HEAP_PAGE_SHIFT, .size_class = PURR_HEAP_SMALL + pl.shift};
            }
        }
    }
    for (uint32_t i = 0; i < t.count; i++) {
        block *b = &t.blocks[i];
        const heap_at *k = &t.heaps[b->heap];
        b->handle = purr_handle_of(where_of(s, k->id, k->run), b->offset);
        const extras *e = k->run == 0 ? extras_of(k->id) : NULL;
        b->extra = e && (b->offset == e->kept || b->offset == e->text_block || b->offset == e->list_block || b->offset == e->misheaded);
        b->kind = b->extra ? LIST : kind_of(b);
    }
}

// `size` bytes from `from`, as they are
static uint32_t lay_bytes(const uint32_t from, const uint32_t size)
{
    PURR_CHECK(from + size <= t.size && t.laid + size <= t.size);
    if (from + size > t.size || t.laid + size > t.size) return t.size;
    for (uint32_t i = 0; i < size; i++) {
        t.image[t.laid] = t.bytes[from + i];
        t.map[t.laid++] = from + i;
    }
    return from + size;
}

// A table as purr_table_pack writes it, from `from`: its count, then each column whole, chunk after chunk. Laid
// out row by row
static uint32_t lay_table(const purr_table *table, const purr_columns *c, uint32_t from)
{
    from = lay_bytes(from, 4);
    uint32_t rows = 0;
    for (uint32_t chunk = 0; chunk < table->chunks; chunk++) rows += purr_table_rows(table, c->shift, chunk);
    uint32_t *column = malloc(c->count * sizeof *column); // Where each starts
    if (!column) return t.size;
    for (uint32_t k = 0, at = from; k < c->count; k++) {
        column[k] = at;
        at += rows * c->sizes[k];
    }
    for (uint32_t r = 0; r < rows; r++) {
        for (uint32_t k = 0; k < c->count; k++) (void)lay_bytes(column[k] + r * c->sizes[k], c->sizes[k]);
    }
    free(column);
    for (uint32_t k = 0; k < c->count; k++) from += rows * c->sizes[k];
    return from;
}

static void lay_begin(void)
{
    t.image = malloc(t.size);
    t.map = malloc((size_t)t.size * sizeof *t.map);
    PURR_REQUIRE(t.image && t.map);
    t.laid = 0;
}

// The match's bytes, as purr_world_pack writes them: the world's own and its entities', its tables, its queue,
// its tasks' table (one column, a task's row whole), its heaps
static void lay_world(const side *s)
{
    const purr_world *w = s->w;
    lay_begin();
    uint32_t at = lay_bytes(0, (uint32_t)sizeof *w + purr_entities_packed_size(&w->entities));
    at = lay_table(&w->arch0_Thing, &purr_columns_arch0_Thing, at);
    at = lay_table(&w->arch1_Main, &purr_columns_arch1_Main, at);
    at = lay_bytes(at, purr_queue_packed_size(&w->commands));
    at = lay_bytes(at, t.size - at - purr_heaps_packed_size(&w->heap));
    at = lay_bytes(at, purr_heaps_packed_size(&w->heap));
    PURR_CHECK(at == t.size && t.laid == t.size);
}

// The local state's: its fields attached to the match's entities are whole rows already
static void lay_local(const side *s)
{
    (void)s;
    lay_begin();
    (void)lay_bytes(0, t.size);
}

// A handle written where the image's bytes from `at` are
static void put(uint8_t *bytes, const uint32_t at, const purr_handle h)
{
    for (uint32_t i = 0; i < sizeof h; i++) bytes[t.map[at + i]] = (uint8_t)(h >> (8u * i));
}

// Each place a block's handle is in the bytes, the block's index beside it
#define MAX_PLACES (1u << 17)
static uint32_t places[MAX_PLACES][2];
static uint32_t place_count;

// Whether the intake refuses the bytes for `want`, at `at` (the handle or the offset it names)
static bool refused_at(const side *s, const uint8_t *bytes, const char *want, const uint64_t at)
{
    (void)purr_intake_last_refusal(NULL);
    if (s->unpack(s->scratch, bytes, t.size)) {
        s->release(s->scratch);
        return false;
    }
    uint64_t where = 0;
    const char *why = purr_intake_last_refusal(&where);
    return why && strstr(why, want) && where == at;
}

// Each block's handle, looked for at every byte of the image. A field's bytes needn't be 8-aligned there (what's
// before them is counts and varints), so a value can be found where no field is: a heap 0's handle in run 0 is its
// offset times 256, which bytes of small ints and zeros can be.
static void find_handles(void)
{
    place_count = 0;
    enum { ROOM = 1u << 16 };
    static uint32_t table[ROOM]; // A block's index plus one, by its handle
    memset(table, 0, sizeof table);
    for (uint32_t i = 0; i < t.count; i++) {
        uint32_t slot = (uint32_t)((t.blocks[i].handle * UINT64_C(0x9e3779b97f4a7c15)) >> 48);
        while (table[slot]) slot = (slot + 1u) & (ROOM - 1u);
        table[slot] = i + 1u;
    }
    for (uint32_t at = 0; at + 8u <= t.size; at++) {
        uint64_t v;
        memcpy(&v, t.image + at, sizeof v);
        if (!v) continue;
        for (uint32_t slot = (uint32_t)((v * UINT64_C(0x9e3779b97f4a7c15)) >> 48); table[slot]; slot = (slot + 1u) & (ROOM - 1u)) {
            block *b = &t.blocks[table[slot] - 1u];
            if (b->handle != v) continue;
            if (!b->found++) b->at = at;
            PURR_REQUIRE(place_count < MAX_PLACES);
            places[place_count][0] = table[slot] - 1u;
            places[place_count++][1] = at;
            break;
        }
    }
}

// Which of the places a block's handle was found is its field's, where it was found more than once: the one whose
// handle, put past every heap's places, the intake refuses as naming no block, there, in its own run and in
// another. The others are bytes of something else, which a handle there doesn't make one, or overlap a handle of
// another block, whose refusal is at another offset. A heap 0's handle in run 0 is its offset times 256, so one a
// byte before a chunk's offset (a grid's record, a list's directory) is found too, and a handle past the places put
// there makes that offset past them: in another run, the run's bits go into the offset, and that refusal is
// elsewhere. A field the walk leaves out has none, and the block is found nowhere.
static void resolve(const side *s)
{
    uint8_t *bytes = malloc(t.size);
    PURR_REQUIRE(bytes);
    uint32_t most = 0;
    for (uint32_t h = 0; h < t.heap_count; h++) most = t.heaps[h].h->pages > most ? t.heaps[h].h->pages : most;
    const uint64_t beyond = (uint64_t)(most + 1u) << PURR_HEAP_PAGE_SHIFT;
    for (uint32_t i = 0; i < t.count; i++) {
        block *b = &t.blocks[i];
        if (b->found < 2 || b->chunk || b->extra) continue;
        const heap_at *k = &t.heaps[b->heap];
        const purr_handle past = purr_handle_of(where_of(s, k->id, k->run), beyond);
        const purr_handle elsewhere = purr_handle_of(where_of(s, k->id, (k->run + 1u) % PURR_HEAP_RUNS), beyond);
        uint32_t fields = 0;
        for (uint32_t p = 0; p < place_count; p++) {
            if (places[p][0] != i) continue;
            memcpy(bytes, t.bytes, t.size);
            put(bytes, places[p][1], past);
            if (!refused_at(s, bytes, "names no block", beyond)) continue;
            put(bytes, places[p][1], elsewhere);
            if (refused_at(s, bytes, "names no block", beyond) && !fields++) b->at = places[p][1];
        }
        b->found = fields;
    }
    free(bytes);
}

// The blocks a found grid or list names by offset: a grid's chunks, a list's in chunks
static uint32_t find_chunks(void)
{
    uint32_t chunks = 0;
    for (uint32_t i = 0; i < t.count; i++) {
        const block *b = &t.blocks[i];
        if (!b->found) continue;
        const purr_block *k = block_of(b);
        if (b->kind == GRID) {
            const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(k + 1);
            const purr_grid_record *records = purr_grid_records(d);
            for (uint32_t r = 0; r < d->records; r++) {
                const uint32_t c = block_at(b->heap, records[r].block);
                PURR_CHECK(c != UINT32_MAX);
                if (c != UINT32_MAX && !t.blocks[c].chunk) chunks++, t.blocks[c].chunk = true;
            }
        } else if (b->kind == LIST && (k->b & PURR_LIST_CHUNKED) && k->b != PURR_LIST_ASSET) {
            const uint64_t *directory = (const uint64_t *)(const void *)(k + 1);
            for (uint32_t r = 0; r < (k->b & ~PURR_LIST_CHUNKED); r++) {
                const uint32_t c = block_at(b->heap, directory[r]);
                PURR_CHECK(c != UINT32_MAX);
                if (c != UINT32_MAX && !t.blocks[c].chunk) chunks++, t.blocks[c].chunk = true;
            }
        }
    }
    return chunks;
}

// How many of the texts handles name start with `prefix`
static uint32_t texts_starting(const char *prefix)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < t.count; i++) {
        const block *b = &t.blocks[i];
        if (b->found == 1 && b->kind == TEXT && strncmp((const char *)(block_of(b) + 1), prefix, strlen(prefix)) == 0) n++;
    }
    return n;
}

// How far a list's block has bytes that aren't zeros, after its header
static uint64_t used_bytes(const block *b)
{
    const purr_block *k = block_of(b);
    const uint8_t *data = (const uint8_t *)(k + 1);
    uint64_t used = 0;
    for (uint64_t i = 0, room = ((uint64_t)16 << b->size_class) - sizeof *k; i < room; i++) {
        if (data[i]) used = i + 1u;
    }
    return used;
}

// Another found block of the same kind in the same owner's heap, any run's: UINT32_MAX for none. For a list, one
// that fits the field's elements, whatever they are, so that whichever of the two the walk comes to second is
// refused as named already. The field's own list says what its elements can be: no more than its room over its
// capacity, and more than its bytes in use over its count (past its count it's zeros). So a list of the same size
// class, no more capacity, and its own bytes in use within its count of the least those can be, fits. Without one
// (`fits` false), the field's list may be refused first for not fitting.
static uint32_t sibling_of(const uint32_t i, bool *fits)
{
    const block *b = &t.blocks[i];
    const purr_block *own = block_of(b);
    const uint64_t least = own->a ? used_bytes(b) / own->a + 1u : 0u; // The least an element of it can be
    uint32_t any = UINT32_MAX;
    for (uint32_t j = 0; j < t.count; j++) {
        const block *o = &t.blocks[j];
        if (j == i || o->found != 1 || o->chunk || o->extra || o->kind != b->kind || t.heaps[o->heap].id != t.heaps[b->heap].id) continue;
        const purr_block *theirs = block_of(o);
        // A grid of as many axes: any such directory is the field's type's, and its chunks the type's size
        if (b->kind == GRID && ((const purr_grid_dir *)(const void *)(theirs + 1))->dims != ((const purr_grid_dir *)(const void *)(own + 1))->dims) {
            continue;
        }
        if (any == UINT32_MAX) any = j;
        const bool chunked = (theirs->b & PURR_LIST_CHUNKED) || (own->b & PURR_LIST_CHUNKED);
        if (b->kind != LIST
            || (own->a && !chunked && o->size_class == b->size_class && theirs->b <= own->b && used_bytes(o) <= (uint64_t)theirs->a * least)) {
            *fits = true;
            return j;
        }
    }
    *fits = false;
    return any;
}

enum { PAST, FREED, TWICE, WRONG, SCRATCH, PACK, ELSEWHERE, MISHEADED, FORGERIES };
static const char *const forgery_names[FORGERIES] = {"past its heap's places", "a free block", "another field's block",
                                                      "a block of the wrong kind", "a scratch handle", "past the pack",
                                                      "the other world's", "a block whose header isn't its own"};

static purr_handle forgery(const side *s, const uint32_t i, const uint32_t how, const char **why, bool *strict)
{
    *strict = true;
    const block *b = &t.blocks[i];
    const heap_at *k = &t.heaps[b->heap];
    const extras *e = extras_of(k->id);
    switch (how) {
    case PAST:
        *why = "names no block";
        return purr_handle_of(where_of(s, k->id, k->run), (uint64_t)(k->h->pages + 1u) << PURR_HEAP_PAGE_SHIFT);
    case FREED:
        *why = "names a free block";
        return purr_handle_of(where_of(s, k->id, 0), e->free_block);
    case TWICE: {
        *why = "named already";
        bool fits = false;
        const uint32_t other = sibling_of(i, &fits);
        *strict = fits;
        if (other == UINT32_MAX) printf("    %s: no other %s in heap %u\n", s->name, kind_names[b->kind], k->id);
        PURR_CHECK(other != UINT32_MAX); // The game has two of each kind in each owner's heap
        return other != UINT32_MAX ? t.blocks[other].handle : 0u;
    }
    case WRONG:
        *why = b->kind == TEXT ? "text whose block" : b->kind == GRID ? "a grid whose directory" : "a list whose block";
        return purr_handle_of(where_of(s, k->id, 0), b->kind == TEXT ? e->list_block : e->text_block);
    case SCRATCH:
        *why = "scratch area";
        return purr_handle_of(PURR_IN_SCRATCH, 64);
    case PACK:
        *why = "past the pack";
        return purr_handle_of(PURR_IN_SCRATCH, PURR_PACK_BASE + purr_pack_region_size + 64u);
    case ELSEWHERE: // Its own block, as the other world's
        *why = "another world's or another owner's memory";
        return purr_handle_of(where_of(s, k->id, k->run) ^ PURR_IN_MATCH ^ PURR_IN_LOCAL, b->offset);
    default:
        *why = "a block whose header isn't its own";
        return purr_handle_of(where_of(s, k->id, 0), e->misheaded);
    }
}

// The whole test for one side: the good world taken in, and each handle in it forged each way
static void forge_every_field(const side *s)
{
    add_extras(s);
    t.size = s->pack(s->w, NULL, 0);
    t.bytes = malloc(t.size);
    PURR_REQUIRE(t.bytes && s->pack(s->w, t.bytes, t.size) == t.size);
    s->lay(s);
    find_heaps(s->heaps(s->w));
    find_blocks(s);
    find_handles();
    const uint32_t chunks = find_chunks();
    resolve(s);
    // Each block out named by one handle in the bytes, or a chunk, or the test's own (whose values found in the
    // bytes are something else's)
    uint32_t handles = 0, extra = 0, by_kind[KINDS] = {0}, wrong = 0;
    for (uint32_t i = 0; i < t.count; i++) {
        const block *b = &t.blocks[i];
        extra += b->extra;
        if (b->found == 1 && !b->chunk && !b->extra) {
            handles++;
            by_kind[b->kind]++;
        } else if (b->chunk == b->extra) {
            if (wrong++ < 8) {
                const purr_block *k = block_of(b);
                printf("    %s: the block at 0x%llx of heap %u (run %u), class %u, a %u, b %u, a %s, found %u times%s:", s->name,
                       (unsigned long long)b->offset, t.heaps[b->heap].id, t.heaps[b->heap].run, b->size_class, k->a, k->b,
                       kind_names[b->kind], b->found, b->chunk ? ", a chunk and the test's" : "");
                const uint8_t *data = (const uint8_t *)(k + 1);
                for (uint32_t j = 0; j < 32u && j + sizeof *k < (16u << b->size_class); j++) printf(" %02x", data[j]);
                printf("\n");
            }
        }
    }
    PURR_CHECK(wrong == 0);
    PURR_CHECK(extra == 4u * t.id_count);
    // The good world: its walk names every block out but the test's, and it is taken in
    purr_intake_counts counts = {0};
    PURR_CHECK(s->intake(s->w, &counts));
    PURR_CHECK(counts.out == t.count && counts.waiting == 0);
    PURR_CHECK(counts.named == handles + chunks);
    PURR_CHECK(s->unpack(s->scratch, t.bytes, t.size));
    s->release(s->scratch);
    printf("    %s: %u handles (%u texts, %u lists, %u grids), %u chunks, %u blocks of the test's named by nothing\n", s->name,
           handles, by_kind[TEXT], by_kind[LIST], by_kind[GRID], chunks, extra);
    // Each handle forged each way, and refused for that reason
    uint8_t *bytes = malloc(t.size);
    PURR_REQUIRE(bytes);
    uint32_t tried = 0, taken_in = 0, misnamed = 0, twice = 0, unfit = 0, twice_by_kind[KINDS] = {0};
    for (uint32_t i = 0; i < t.count; i++) {
        const block *b = &t.blocks[i];
        if (b->found != 1 || b->chunk || b->extra) continue;
        for (uint32_t how = 0; how < FORGERIES; how++) {
            const char *want = NULL;
            bool strict = true;
            const purr_handle h = forgery(s, i, how, &want, &strict);
            memcpy(bytes, t.bytes, t.size);
            put(bytes, b->at, h);
            (void)purr_intake_last_refusal(NULL);
            tried++;
            if (s->unpack(s->scratch, bytes, t.size)) {
                s->release(s->scratch);
                if (taken_in++ < 8) {
                    printf("    %s: a %s's handle at byte %u, forged as %s, was taken in\n", s->name, kind_names[b->kind],
                           t.map[b->at], forgery_names[how]);
                }
                continue;
            }
            const char *why = purr_intake_last_refusal(NULL);
            if (how == TWICE && why && strstr(why, want)) twice++, twice_by_kind[b->kind]++;
            // A list given another, which the walk took first as this field's and found doesn't hold its elements,
            // or isn't a map's: refused before the second name was come to
            if (how == TWICE && why && !strstr(why, want) && (strstr(why, "a list") || strstr(why, "a map"))) {
                unfit++;
                (void)strict;
                continue;
            }
            if (!why || !strstr(why, want)) {
                if (misnamed++ < 8) {
                    printf("    %s: a %s's handle at byte %u, forged as %s, was refused as \"%s\"\n", s->name,
                           kind_names[b->kind], t.map[b->at], forgery_names[how], why ? why : "(not by the intake)");
                }
            }
        }
    }
    free(bytes);
    printf("    %s: %u forgeries, %u taken in, %u refused for another reason; %u named twice refused so, %u lists given one of "
           "another shape refused as not fitting first\n",
           s->name, tried, taken_in, misnamed, twice, unfit);
    PURR_CHECK(tried == handles * FORGERIES);
    PURR_CHECK(taken_in == 0);
    PURR_CHECK(misnamed == 0);
    for (uint32_t k = 0; k < KINDS; k++) PURR_CHECK(!by_kind[k] || twice_by_kind[k] > 0);
    free(t.bytes);
    free(t.image);
    free(t.map);
    t.bytes = t.image = NULL;
    t.map = NULL;
}

// ---------------------------------------------------------------------------
// The world: ticked, its views run, two commands waiting

static purr_world world, other;
static purr_local local, other_local;
static purr_views views;
static purr_devices devices;

static void frame(void)
{
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
}

static void shout(const int32_t n, const uint32_t sequence)
{
    local.UI.send = true;
    local.UI.n = n;
    frame();
    uint32_t size = 0;
    const uint8_t *data = purr_local_command(&local, 0, &size);
    PURR_REQUIRE(data && size);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, sequence, data, size));
    purr_local_command_sent(&local, 0);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    for (int i = 0; i < 6; i++) {
        purr_world_tick(&world);
        frame();
    }
}

PURR_TEST(intake_fields_every_handle_forged_is_refused)
{
    start();
    shout(7, 1);
    shout(8, 2);
    // What the world holds, of each kind of field: the kinds the game declares are all in it
    PURR_REQUIRE(world.State.big.at && world.State.more.at && world.State.cells.at);
    const side match = {"match", PURR_IN_MATCH, &world, &other, world_pack, world_unpack, world_release, world_heaps, world_intake, lay_world};
    forge_every_field(&match);
    PURR_CHECK(texts_starting("t:thing") >= 6);  // A component's
    PURR_CHECK(texts_starting("t:key") >= 6);    // ...its map's keys
    PURR_CHECK(texts_starting("t:pair") >= 6);   // ...its list of values that hold text
    PURR_CHECK(texts_starting("t:state") == 1);  // A singleton's
    PURR_CHECK(texts_starting("t:s0") + texts_starting("t:s1") + texts_starting("t:s2") + texts_starting("t:s3") >= 2); // ...its map's keys
    PURR_CHECK(texts_starting("t:shout") == 2);  // A command's, waiting
    PURR_CHECK(texts_starting("t:kept") >= 2);   // A task's frame
    PURR_CHECK(texts_starting("t:said") >= 2);   // ...an event's value in one
    PURR_CHECK(texts_starting("t:word") == 1);   // A finished task's result, kept for its handle
    PURR_CHECK(world.State.word.purr_id && world.State.listed.purr_id);
    const side mine = {"local", PURR_IN_LOCAL, &local, &other_local, local_pack, local_unpack, local_release, local_heaps, local_intake, lay_local};
    forge_every_field(&mine);
    PURR_CHECK(texts_starting("t:label") == 7); // The fields attached to the six things and to the singleton
    PURR_CHECK(texts_starting("t:noted") == 1); // A finished local task's result, kept for its handle
    purr_local_free(&local);
    purr_local_free(&other_local);
    purr_world_free(&world);
    purr_world_free(&other);
}

// ---------------------------------------------------------------------------
// Each of a value's own refusals (intake.c's, and heap.c's for a heap's free blocks), reached: a grid's directory, a
// record or a chunk, a list's header, directory or chunk, a map's entries, index or counts, or a free block, forged
// in the world, which is packed, put back from good bytes, and the forged bytes taken in. A forging is a value
// grid.c, list.c, map.c and the heap never make, so a refusal nothing reaches is a hole: it was one that let through
// a directory listed by chunk whose count of chunks wrapped round to its slots.
//
// The singleton's values: `cells`, 200 by 100 and listed by chunk; `space`, 40 by 24 by 16 and listed by chunk;
// `open`, 40 wide and open along y, hashed; `big`, a list in chunks; `numbers`, a list; `counts`, a map.

enum { CELLS, SPACE, OPEN, BIG, NUMBERS, COUNTS, HEAP };

typedef struct value_forging {
    const char *name;
    uint32_t value;
    const char *want;
} value_forging;

#define DOESNT_FIT "a grid whose directory doesn't fit its block or its type"
#define NO_GRID "a grid whose size or kind of table is none a grid has"
#define BY_CHUNK "a grid whose table by chunk doesn't fit its size"
#define HASHED "a grid whose hashed table isn't a power of two with room to spare"
#define ONCE "a grid whose table doesn't name each chunk once"
#define PLACE "a grid whose chunk isn't at its place in its table"
#define CHUNK_TAKEN "a chunk that's free, named already, or waiting to be freed"
#define CHUNKS_UNHELD "a list in chunks whose block doesn't hold them"
#define INDEX_ONCE "a map whose index doesn't name each live entry once"

enum {
    NO_ROOM, MORE_RECORDS, AXES, ROOM_PAST,
    SIZE_BELOW, SIZE_PAST_AXES, HASHED_SIZED, FLAT_OPEN, WRAPS, TOO_MANY,
    CHUNKS_OFF, CHUNKS_PAST_AXES, SLOTS_OFF,
    SLOTS_ODD, SLOTS_ROOM, SLOTS_NONE,
    TABLE_PAST, TABLE_TWICE, TABLE_MISSES,
    PLACE_OFF, PLACE_PAST,
    CHUNK_PAST, CHUNK_FREE, CHUNK_TWICE, CHUNK_CLASS,
    LIST_DIRECTORY_PAST, LIST_COUNT_PAST, LIST_CHUNK_SMALL, LIST_CHUNK_UNZEROED, LIST_ASSET,
    MAP_LAST_ORDER, MAP_ORDER_NONE, MAP_LIVE_OFF, MAP_INDEX_PAST, MAP_INDEX_MISSES,
    FREE_UNZEROED,
    VALUE_FORGINGS
};

static const value_forging value_forgings[VALUE_FORGINGS] = {
    {"a grid with no room, no records and an empty table", CELLS, DOESNT_FIT},
    {"a grid with more records than room", CELLS, DOESNT_FIT},
    {"a grid of three axes for a type of two", CELLS, DOESNT_FIT},
    {"a grid with room past its block", CELLS, DOESNT_FIT},
    {"a grid with a size below zero", CELLS, NO_GRID},
    {"a grid with a size on an axis its type hasn't", CELLS, NO_GRID},
    {"a grid with a hashed table for a size listed by chunk", CELLS, NO_GRID},
    {"an open grid with a table by chunk", OPEN, NO_GRID},
    {"a grid with a table by chunk of 2^22 by 2^21 by 2^21 chunks and no slots", SPACE, NO_GRID},
    {"a grid with a table by chunk of 2^17 chunks and no slots", SPACE, NO_GRID},
    {"a grid with more chunks along x than its size has", CELLS, BY_CHUNK},
    {"a grid of two axes with two chunks along z", CELLS, BY_CHUNK},
    {"a grid with a slot fewer than its chunks", CELLS, BY_CHUNK},
    {"a hashed grid with 24 slots", OPEN, HASHED},
    {"a hashed grid with as many slots as room", OPEN, HASHED},
    {"a hashed grid with no slots", OPEN, HASHED},
    {"a grid with a slot naming a record past its records", CELLS, ONCE},
    {"a grid with two slots naming one record", CELLS, ONCE},
    {"a grid with a record no slot names", CELLS, ONCE},
    {"a grid with a record in another chunk's slot", CELLS, PLACE},
    {"a grid with a record past its chunks along x", CELLS, PLACE},
    {"a grid's chunk past its heap's places", CELLS, "a handle that names no block of its heap"},
    {"a grid's chunk that's a free block", CELLS, CHUNK_TAKEN},
    {"a grid's chunk another grid names", CELLS, CHUNK_TAKEN},
    {"a grid's chunk of another size", CELLS, "a grid's chunk of another size than its type's"},
    {"a list in chunks with more chunks than its block holds", BIG, CHUNKS_UNHELD},
    {"a list in chunks with a count past its chunks", BIG, CHUNKS_UNHELD},
    {"a list in chunks whose chunk is a small block", BIG, "a list's chunk that isn't a page of its own"},
    {"a list in chunks with an element past its count", BIG, "a list in chunks that isn't zeros past its count"},
    {"a list that says it's an asset's, in a heap with none", NUMBERS,
     "an asset list its heap's assets don't have, or of another kind than its field's"},
    {"a map whose last order is below zero", COUNTS, "a map whose last order is none an entry can follow"},
    {"a map with an entry of no order", COUNTS, "a map whose entries' orders aren't in order"},
    {"a map with a live entry more than its count", COUNTS, "a map whose count or index doesn't fit its entries"},
    {"a map whose index names an entry past its entries", COUNTS, INDEX_ONCE},
    {"a map whose index leaves out a live entry", COUNTS, INDEX_ONCE ", with an empty slot"},
    {"a heap with a free block that isn't zeros", HEAP, "a free block that isn't zeros"},
};

// Blocks of the singleton's heap a forging names
typedef struct forging_blocks {
    uint64_t free_block, small, past, other_chunk;
} forging_blocks;

static purr_heap *heap_named(const purr_handle at)
{
    return purr_heaps_of(&world.heap, (uint32_t)at & (PURR_HEAP_IDS - 1u));
}

// A value's block, to change, in the heap its handle names
static purr_block *block_named(const purr_handle at)
{
    return purr_heap_write(heap_named(at), purr_handle_offset(at));
}

// A table's slot that's empty, or that isn't: UINT32_MAX for none
static uint32_t slot_where(const purr_grid_dir *d, const bool empty)
{
    const uint32_t *table = purr_grid_table(d);
    for (uint32_t i = 0; i < d->slots; i++) {
        if ((table[i] == 0) == empty) return i;
    }
    return UINT32_MAX;
}

// A directory listed by chunk: record `r`'s slot
static uint32_t place_of(const purr_grid_dir *d, const uint32_t r)
{
    const int32_t *c = purr_grid_records(d)[r].chunk;
    return ((uint32_t)c[2] * (uint32_t)d->chunks[1] + (uint32_t)c[1]) * (uint32_t)d->chunks[0] + (uint32_t)c[0];
}

static void forge_grid(const uint32_t how, purr_grid_dir *d, const purr_grid_shape *s, const forging_blocks *k)
{
    uint32_t *table = purr_grid_table(d);
    purr_grid_record *records = purr_grid_records(d);
    switch (how) {
    case NO_ROOM: // A grid adds a chunk where its room says there's room for one: none, and the record went past its block
        memset(records, 0, d->room * sizeof *records + d->slots * sizeof *table);
        d->room = d->records = 0;
        break;
    case MORE_RECORDS:
        d->records = d->room + 1u;
        break;
    case AXES:
        d->dims = 3;
        break;
    case ROOM_PAST:
        d->room = 1u << 20;
        break;
    case SIZE_BELOW:
        d->size[0] = -200;
        break;
    case SIZE_PAST_AXES:
        d->size[2] = 5;
        break;
    case HASHED_SIZED: { // As grid.c would leave a hashed one: 16 slots, its records put in by their hashes
        d->flat = 0;
        d->slots = 16;
        d->chunks[0] = d->chunks[1] = d->chunks[2] = 1;
        memset(table, 0, 16u * sizeof *table);
        for (uint32_t r = 0; r < d->records; r++) {
            uint32_t slot = purr_grid_hash(records[r].chunk[0], records[r].chunk[1], records[r].chunk[2]) & 15u;
            while (table[slot]) slot = (slot + 1u) & 15u;
            table[slot] = r + 1u;
        }
        break;
    }
    case FLAT_OPEN:
        d->flat = 1;
        d->chunks[0] = (40 + (1 << s->shift[0]) - 1) >> s->shift[0];
        break;
    case WRAPS: // The product of its chunks along each axis is 2^64, which 64 bits hold as 0, its slots
    case TOO_MANY: {
        const int32_t chunks[2][3] = {{1 << 22, 1 << 21, 1 << 21}, {1 << 8, 1 << 8, 2}};
        d->flat = 1;
        d->records = 0;
        d->slots = 0;
        for (uint32_t i = 0; i < 3; i++) {
            d->chunks[i] = chunks[how == TOO_MANY][i];
            PURR_REQUIRE(((int64_t)d->chunks[i] << s->shift[i]) <= INT32_MAX);
            d->size[i] = d->chunks[i] << s->shift[i];
        }
        break;
    }
    case CHUNKS_OFF:
        d->chunks[0]++;
        break;
    case CHUNKS_PAST_AXES:
        d->chunks[2] = 2;
        break;
    case SLOTS_OFF:
        d->slots--;
        break;
    case SLOTS_ODD:
        d->slots = 24;
        break;
    case SLOTS_ROOM:
        d->slots = d->room;
        break;
    case SLOTS_NONE:
        d->slots = 0;
        break;
    case TABLE_PAST:
        table[slot_where(d, false)] = d->records + 1u;
        break;
    case TABLE_TWICE:
        table[slot_where(d, true)] = table[slot_where(d, false)];
        break;
    case TABLE_MISSES:
        table[place_of(d, 0)] = 0;
        break;
    case PLACE_OFF: {
        const uint32_t at = place_of(d, 0), empty = slot_where(d, true);
        table[empty] = table[at];
        table[at] = 0;
        break;
    }
    case PLACE_PAST: // Its slot as it was
        records[0].chunk[0] = d->chunks[0];
        break;
    case CHUNK_PAST:
        records[0].block = k->past;
        break;
    case CHUNK_FREE:
        records[0].block = k->free_block;
        break;
    case CHUNK_TWICE:
        records[0].block = k->other_chunk;
        break;
    default:
        records[0].block = k->small;
        break;
    }
}

static void forge_list(const uint32_t how, const forging_blocks *k)
{
    purr_block *b = block_named(how == LIST_ASSET ? world.State.numbers.at : world.State.big.at);
    const uint32_t chunks = b->b & ~PURR_LIST_CHUNKED, per = PURR_LIST_CHUNK / (uint32_t)sizeof(int32_t);
    uint64_t *directory = (uint64_t *)(void *)(b + 1);
    switch (how) {
    case LIST_DIRECTORY_PAST:
        b->b = PURR_LIST_CHUNKED | (uint32_t)((((size_t)16 << purr_block_class(b)) - sizeof *b) / sizeof *directory + 1u);
        break;
    case LIST_COUNT_PAST:
        b->a = chunks * per + 1u;
        break;
    case LIST_CHUNK_SMALL:
        directory[0] = k->small;
        break;
    case LIST_CHUNK_UNZEROED: { // The element after its last in its last chunk
        const uint32_t kept = b->a - (chunks - 1u) * per, last = (uint32_t)directory[chunks - 1u];
        PURR_REQUIRE(kept < per);
        ((int32_t *)(void *)(block_named(purr_handle_of(purr_handle_where(world.State.big.at), last)) + 1))[kept] = 1;
        break;
    }
    default:
        b->b = PURR_LIST_ASSET;
        break;
    }
}

static void forge_map(const uint32_t how)
{
    purr_map *m = &world.State.counts;
    const purr_block *entries = block_named(m->entries.at);
    uint32_t *index = (uint32_t *)(void *)(block_named(m->index.at) + 1);
    const uint32_t slots = block_named(m->index.at)->a;
    switch (how) {
    case MAP_LAST_ORDER:
        m->last_order = -1;
        break;
    case MAP_ORDER_NONE: // Its first entry's order, the first of its bytes
        memset(block_named(m->entries.at) + 1, 0, sizeof(int64_t));
        break;
    case MAP_LIVE_OFF:
        m->live++;
        break;
    default: // A slot that names an entry: past its entries, or none
        for (uint32_t s = 0; s < slots; s++) {
            if (!index[s]) continue;
            index[s] = how == MAP_INDEX_PAST ? entries->a + 1u : 0u;
            return;
        }
        PURR_CHECK(false);
    }
}

// The bytes of the world forged `how`. The world itself is put back from `good` after. A free block comes in bytes
// only in a delta, whose pages are as their bytes say: a world packed whole has its free blocks as zeros.
static uint8_t *forged_world(const uint32_t how, const forging_blocks *k, uint32_t *size)
{
    const purr_grid grids[3] = {world.State.cells, world.State.space, world.State.open};
    const purr_grid_shape *shapes[3] = {&purr_shape_Grid2_int, &purr_shape_Grid3_int, &purr_shape_Grid2_int};
    const uint32_t value = value_forgings[how].value;
    if (value <= OPEN) forge_grid(how, (purr_grid_dir *)(void *)(block_named(grids[value].at) + 1), shapes[value], k);
    else if (value <= NUMBERS) forge_list(how, k);
    else if (value == COUNTS) forge_map(how);
    else { // A byte past its link, in a delta against nothing
        memset(&block_named(purr_handle_of(purr_handle_where(world.State.cells.at), k->free_block))->a, 1, 1);
        uint8_t *delta = purr_game_api.pack_delta(&world, NULL, NULL, 0, false, size);
        if (!delta) abort();
        return delta;
    }
    *size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(*size);
    if (!bytes || purr_world_pack(&world, bytes, *size) != *size) abort();
    return bytes;
}

PURR_TEST(intake_fields_each_refusal_of_a_value_is_reached)
{
    start();
    // What the forgings need: a record in `cells` and a free slot beside it, `space` by chunk, `open` hashed with
    // records, `big` in chunks with room in its last, `counts` with a live entry
    PURR_REQUIRE(world.State.cells.at && world.State.space.at && world.State.open.at && world.State.more.at && world.State.big.at);
    const purr_grid_dir *cells = (const purr_grid_dir *)(const void *)(block_named(world.State.cells.at) + 1);
    const purr_grid_dir *space = (const purr_grid_dir *)(const void *)(block_named(world.State.space.at) + 1);
    const purr_grid_dir *open = (const purr_grid_dir *)(const void *)(block_named(world.State.open.at) + 1);
    PURR_REQUIRE(cells->flat && cells->records >= 1 && slot_where(cells, true) != UINT32_MAX && space->flat && space->records >= 1);
    PURR_REQUIRE(!open->flat && open->records >= 1);
    PURR_REQUIRE((block_named(world.State.big.at)->b & PURR_LIST_CHUNKED) && world.State.numbers.at && world.State.counts.live >= 1);
    purr_heap *h = heap_named(world.State.cells.at);
    forging_blocks k = {.past = (uint64_t)(h->pages + 1u) << PURR_HEAP_PAGE_SHIFT,
                        .other_chunk = purr_grid_records((const purr_grid_dir *)(const void *)(block_named(world.State.more.at) + 1))[0].block};
    k.small = purr_heap_alloc(h, 8); // Named by nothing, as a good world can have
    k.free_block = purr_heap_alloc(h, 8);
    (void)purr_heap_alloc(h, 8);
    purr_heap_release(h, k.free_block);
    purr_heap_flush(h);
    // The good world, with those: taken in, and kept to put the world back after each forging
    PURR_CHECK(purr_world_intake(&world, NULL));
    const uint32_t good_size = purr_world_pack(&world, NULL, 0);
    uint8_t *good = malloc(good_size);
    PURR_REQUIRE(good && purr_world_pack(&world, good, good_size) == good_size);
    uint32_t reached = 0;
    for (uint32_t how = 0; how < VALUE_FORGINGS; how++) {
        const value_forging *f = &value_forgings[how];
        uint32_t size = 0;
        uint8_t *bytes = forged_world(how, &k, &size);
        PURR_REQUIRE(purr_world_unpack(&world, good, good_size));
        (void)purr_intake_last_refusal(NULL);
        const char *why = NULL;
        if (f->value == HEAP ? purr_game_api.unpack_delta(&other, NULL, bytes, size) : purr_world_unpack(&other, bytes, size)) {
            purr_world_free(&other);
        } else why = purr_intake_last_refusal(NULL);
        free(bytes);
        if (why && strcmp(why, f->want) == 0) {
            reached++;
            continue;
        }
        printf("    %s: %s%s%s\n", f->name, why ? "refused as \"" : "taken in", why ? why : "", why ? "\"" : "");
    }
    printf("    %u values forged, %u refused for their reasons\n", VALUE_FORGINGS, reached);
    PURR_CHECK(reached == VALUE_FORGINGS);
    free(good);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&other);
}

// A grid and a list of the pack's are the program's own, and checked as values all the same: a grid's chunks, and a
// list's elements, within the pack. A field given one forged past the pack's region is refused, and one given it as
// it was is taken in.
PURR_TEST(intake_fields_a_grid_or_a_list_of_the_pack_past_it_is_refused)
{
    start();
    static purr_color pixels[40 * 24];
    pixels[0] = pixels[40 * 24 - 1] = (purr_color){0.5f, 0.25f, 0.125f, 1.0f};
    // Cells of colors in chunks of the field's sides, so its directory is the field's type's
    const purr_grid_shape colors = {sizeof(purr_color), 2u, {purr_shape_Grid2_int.shift[0], purr_shape_Grid2_int.shift[1], 0u}, NULL};
    purr_pack_builder builder = {0};
    const uint8_t content[32] = {7};
    const uint64_t at = purr_pack_grid(&builder, content, 40, 24, pixels, &colors);
    purr_pack_name(&builder, "intake.picture", PURR_PACK_GRID, at, 0u, 0u);
    const uint64_t listed = purr_pack_list(&builder, (const uint64_t[]){at, at}, 2);
    purr_pack_name(&builder, "intake.listed", PURR_PACK_LIST, listed, 2, PURR_PACK_GRID);
    size_t size = 0;
    uint8_t *bytes = purr_pack_end(&builder, &size);
    PURR_REQUIRE(bytes && purr_pack_load(bytes, size));
    free(bytes);
    purr_pack_use();
    const purr_handle picture = purr_pack_handle(purr_pack_find("intake.picture", PURR_PACK_GRID));
    const purr_handle list = purr_pack_handle(purr_pack_find("intake.listed", PURR_PACK_LIST));
    PURR_REQUIRE(picture && purr_pack_holds(picture) && list && purr_pack_holds(list));
    // The loaded region's grid and list: its first record's chunk, and the list's count, moved past it and put back
    purr_grid_dir *d = (purr_grid_dir *)(uintptr_t)purr_pack_span(purr_handle_offset(picture) + sizeof(purr_block), sizeof *d);
    purr_block *l = (purr_block *)(uintptr_t)purr_pack_span(purr_handle_offset(list), sizeof *l);
    PURR_REQUIRE(d && d->records >= 1u && l && l->a == 2u);
    const uint64_t chunk = purr_grid_records(d)[0].block;
    const purr_grid kept_grid = world.State.cells;
    const purr_list kept_list = world.State.numbers;
    uint32_t refused = 0, taken = 0;
    for (int forged = 3; forged >= 0; forged--) {
        const bool grid = forged & 1;
        purr_grid_records(d)[0].block = forged == 3 ? PURR_PACK_BASE + purr_pack_region_size : chunk;
        l->a = forged == 2 ? INT32_MAX : 2u;
        if (grid) world.State.cells.at = picture;
        else world.State.numbers.at = list;
        const uint32_t n = purr_world_pack(&world, NULL, 0);
        uint8_t *packed = malloc(n);
        PURR_REQUIRE(packed && purr_world_pack(&world, packed, n) == n);
        world.State.cells = kept_grid;
        world.State.numbers = kept_list;
        (void)purr_intake_last_refusal(NULL);
        const char *want = grid ? "a grid of the pack's whose chunk is past the pack" : "a list of the pack's whose elements are past the pack";
        if (purr_world_unpack(&other, packed, n)) {
            taken += forged < 2;
            purr_world_free(&other);
        } else {
            const char *why = purr_intake_last_refusal(NULL);
            printf("    the pack's %s%s: refused as \"%s\"\n", grid ? "grid" : "list", forged >= 2 ? ", past the pack" : "", why ? why : "(not by the intake)");
            refused += forged >= 2 && why && strcmp(why, want) == 0;
        }
        free(packed);
    }
    PURR_CHECK(refused == 2 && taken == 2);
    purr_pack_unload();
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&other);
}

// ---------------------------------------------------------------------------
// Many ticks, taken back in each tick: whole, as a delta against the tick before, and as one against nothing

static bool same(const void *a, const void *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size);
    uint8_t *y = malloc(size);
    purr_world_pack(a, x, size);
    purr_world_pack(b, y, size);
    const bool equal = memcmp(x, y, size) == 0;
    free(x);
    free(y);
    return equal && purr_world_hash(a) == purr_world_hash(b);
}

PURR_TEST(intake_fields_worlds_and_deltas_of_many_ticks_are_taken_in)
{
    static purr_world w, previous, whole, against, from_nothing;
    purr_world_init(&w, 1.0f / 60.0f);
    w.State.churn = true;
    uint32_t taken_whole = 0, taken_against = 0, taken_from_nothing = 0, unnamed = 0;
    for (uint32_t tick = 0; tick < 64; tick++) {
        purr_world_copy(&previous, &w);
        purr_world_tick(&w);
        purr_intake_counts counts = {0};
        PURR_CHECK(purr_world_intake(&w, &counts));
        unnamed += counts.out - counts.waiting - counts.named;
        const uint32_t size = purr_world_pack(&w, NULL, 0);
        uint8_t *bytes = malloc(size);
        PURR_REQUIRE(bytes && purr_world_pack(&w, bytes, size) == size);
        if (purr_world_unpack(&whole, bytes, size) && same(&whole, &w)) taken_whole++;
        free(bytes);
        uint32_t n = 0;
        uint8_t *delta = purr_game_api.pack_delta(&w, &previous, NULL, 0, false, &n);
        if (delta && purr_game_api.unpack_delta(&against, &previous, delta, n) && same(&against, &w)) taken_against++;
        free(delta);
        delta = purr_game_api.pack_delta(&w, NULL, NULL, 0, false, &n);
        if (delta && purr_game_api.unpack_delta(&from_nothing, NULL, delta, n) && same(&from_nothing, &w)) taken_from_nothing++;
        free(delta);
    }
    printf("    64 ticks: %u taken whole, %u as deltas against the tick before, %u against nothing; %u blocks named by nothing\n",
           taken_whole, taken_against, taken_from_nothing, unnamed);
    PURR_CHECK(taken_whole == 64 && taken_against == 64 && taken_from_nothing == 64);
    PURR_CHECK(unnamed == 0);
    PURR_CHECK(w.State.kept > 0 && w.arch0_Thing.count > 0);
    purr_world_free(&w);
    purr_world_free(&previous);
    purr_world_free(&whole);
    purr_world_free(&against);
    purr_world_free(&from_nothing);
}

// ---------------------------------------------------------------------------
// A client sent a world with a forged handle: refused, asked for again, and the match goes on once a good one comes.
// A client takes a world in through the game's unpack_delta alone (load_snapshot, session.c), against its own
// world or against nothing; a client joining a match whose inputs the server still has from its start is sent those,
// not a world, so the world here is the one a client whose own differed is put right with.

static purr_loopback *net;
static purr_server *server;
static purr_client *client;
static double now;
static int who = 0;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    ((Pad *)input)->x = (int32_t)(tick % 5u);
}

static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
}

static purr_game forging_game;
static uint32_t forge_next; // The worlds from now that come forged
static uint32_t forged, forged_against_nothing, forged_refused, forged_named;

// The world the server sent, its singleton's second grid given its first's block (one block named twice, which
// nothing but the intake finds), sent again as a delta against the same base
static bool forging_unpack_delta(void *world_out, const void *base, const uint8_t *data, const uint32_t size)
{
    if (!forge_next) return purr_game_api.unpack_delta(world_out, base, data, size);
    forge_next--;
    static purr_world made;
    if (!purr_game_api.unpack_delta(&made, base, data, size)) return false;
    made.State.more = made.State.cells;
    uint32_t n = 0;
    uint8_t *bytes = purr_game_api.pack_delta(&made, base, NULL, 0, false, &n);
    purr_world_free(&made);
    (void)purr_intake_last_refusal(NULL);
    const bool ok = bytes && purr_game_api.unpack_delta(world_out, base, bytes, n);
    free(bytes);
    forged++;
    forged_against_nothing += base == NULL;
    forged_refused += !ok;
    const char *why = purr_intake_last_refusal(NULL);
    forged_named += why && strstr(why, "named already");
    return ok;
}

PURR_TEST(intake_fields_a_client_sent_a_forged_world_goes_on_once_a_good_one_comes)
{
    now = 0.0;
    net = purr_loopback_create(31);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    forging_game = purr_game_api;
    forging_game.unpack_delta = forging_unpack_delta;
    forge_next = forged = forged_against_nothing = forged_refused = forged_named = 0;
    client = purr_client_create(&(purr_client_desc){.game = &forging_game, .transport = purr_loopback_endpoint(net, 2),
                                                     .server = purr_loopback_address(1), .sample = sample, .user = &who, .lead = 2},
                                now);
    run(2.0);
    PURR_REQUIRE(purr_client_status_of(client).state == PURR_SESSION_CONNECTED);
    // Its world made to differ: the two worlds it's sent next come forged, and the third is good
    ((purr_world *)purr_client_world(client))->State.heard = 50;
    forge_next = 2;
    run(8.0);
    const purr_client_status s = purr_client_status_of(client);
    printf("    %u forged worlds (%u against nothing), %u refused, %u as a block named twice; %u resyncs, %u worlds sent again\n",
           forged, forged_against_nothing, forged_refused, forged_named, s.resyncs, s.world_resends);
    PURR_CHECK(forged == 2 && forged_refused == 2 && forged_named == 2);
    PURR_CHECK(s.state == PURR_SESSION_CONNECTED && s.resyncs == 1);
    PURR_CHECK(s.verified_tick + 30u > purr_server_tick(server));
    const purr_world *verified = purr_client_verified_world(client);
    PURR_CHECK(verified && verified->State.heard == 0 && purr_world_intake(verified, NULL)); // The server's, as hashes said
    purr_client_destroy(client);
    client = NULL;
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
