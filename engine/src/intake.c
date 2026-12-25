#include "purr/intake.h"

#include <stdlib.h>
#include <string.h>

#include "asset_store.h"
#include "purr/pack.h"

// See purr/intake.h. heap.c has
// the marks and what a handle's block is; here is what each kind of value's
// block holds.

// Whether `n` bytes from `p` are zeros.
static bool zeros(const uint8_t *p, const uint64_t n)
{
    uint8_t any = 0;
    for (uint64_t i = 0; i < n; i++) any |= p[i];
    return any == 0;
}

// A value of the pack's: its header, where it and the bytes after it are in the loaded pack, with those bytes'
// count in `room`. NULL, refused, otherwise: a handle kept from a pack that's gone, or one past it. A value of the
// pack's is the program's own, named by any number of worlds, so it's no block of a heap and has no mark.
static const purr_block *pack_block(purr_intake *in, const purr_handle at, uint64_t *room)
{
    const uint64_t offset = purr_handle_offset(at);
    const purr_block *b = offset % 8u ? NULL : (const purr_block *)(const void *)purr_pack_span(offset, sizeof(purr_block));
    if (!b) {
        purr_intake_refuse(in, "a handle of the pack's that's past the pack", at);
        return NULL;
    }
    *room = purr_pack_region_size - (offset - PURR_PACK_BASE) - sizeof(purr_block);
    return b;
}

// What a handle names: a block of its field's heap, named here, or a value of the pack's. NULL, refused, otherwise.
static const purr_block *value_at(purr_intake *in, const purr_handle at, const uint32_t where, uint64_t *room, purr_intake_block *k)
{
    *k = (purr_intake_block){0};
    if (purr_pack_holds(at)) return pack_block(in, at, room);
    if (!purr_intake_take(in, at, where, k)) return NULL;
    *room = k->room;
    return k->b;
}

void purr_intake_text(purr_intake *in, const purr_handle at, const uint32_t where)
{
    if (!at || !in->ok) return;
    uint64_t room;
    purr_intake_block k;
    const purr_block *b = value_at(in, at, where, &room, &k);
    if (!b) return;
    // Its bytes and a zero after them in its block, and as many characters as its bytes have
    const char *bytes = (const char *)(b + 1);
    if ((uint64_t)b->a >= room || bytes[b->a] != 0 || b->a > INT32_MAX || (uint32_t)purr_utf8_chars(bytes, (int32_t)b->a) != b->b) {
        purr_intake_refuse(in, "text whose block doesn't hold its bytes and characters", at);
    }
}

uint32_t purr_intake_list(purr_intake *in, const purr_handle at, const uint32_t where, const uint32_t size, purr_intake_list_at *v)
{
    *v = (purr_intake_list_at){0};
    if (!at || !in->ok) return 0;
    uint64_t room;
    purr_intake_block k;
    const purr_block *b = value_at(in, at, where, &room, &k);
    if (!b) return 0;
    if (!k.b) { // The pack's: its elements side by side after its header, and theirs the pack's too
        if ((uint64_t)b->a * size > room) {
            purr_intake_refuse(in, "a list of the pack's whose elements are past the pack", at);
            return 0;
        }
        *v = (purr_intake_list_at){.elements = (const uint8_t *)(b + 1), .where = PURR_IN_SCRATCH};
        return b->a;
    }
    if (b->b == PURR_LIST_ASSET) { // An asset's: its elements its data's, whose own handles can name the pack alone
        const purr_asset_data *data = purr_intake_leased(in, &k) ? purr_asset_find(k.heap, (const uint8_t *)(b + 1)) : NULL;
        if (!data || data->count != b->a || data->element != size) {
            purr_intake_refuse(in, "an asset list its heap's assets don't have, or of another kind than its field's", at);
            return 0;
        }
        *v = (purr_intake_list_at){.elements = data->bytes, .where = PURR_IN_SCRATCH};
        return b->a;
    }
    // A world's list has zeros past its count, which it hands out as new elements (purr_list_add_zeros)
    if (b->b & PURR_LIST_CHUNKED) {
        const uint32_t chunks = b->b & ~PURR_LIST_CHUNKED;
        const uint32_t per = size && size <= PURR_LIST_CHUNK ? PURR_LIST_CHUNK / size : 0u;
        if (!per || (uint64_t)chunks * sizeof(uint64_t) > room || b->a > (uint64_t)chunks * per) {
            purr_intake_refuse(in, "a list in chunks whose block doesn't hold them", at);
            return 0;
        }
        const uint64_t *directory = (const uint64_t *)(const void *)(b + 1);
        for (uint32_t c = 0; c < chunks; c++) {
            purr_intake_block chunk;
            // Each a page of its own, in the list's heap, that no other list names
            if (!purr_intake_take_in(in, k.heap, k.number, directory[c], true, &chunk)) return 0;
            if (chunk.size_class != PURR_HEAP_SMALL) {
                purr_intake_refuse(in, "a list's chunk that isn't a page of its own", directory[c]);
                return 0;
            }
            const uint64_t first = (uint64_t)c * per;
            const uint64_t kept = b->a > first ? b->a - first < per ? b->a - first : per : 0u;
            if (!zeros((const uint8_t *)(chunk.b + 1) + kept * size, (uint64_t)(per - kept) * size)) {
                purr_intake_refuse(in, "a list in chunks that isn't zeros past its count", at);
                return 0;
            }
        }
        *v = (purr_intake_list_at){.chunks = directory, .heap = k.heap, .per = per, .where = where};
        return b->a;
    }
    if ((uint64_t)b->b * size > room || b->a > b->b || !zeros((const uint8_t *)(b + 1) + (size_t)b->a * size, (uint64_t)(b->b - b->a) * size)) {
        purr_intake_refuse(in, "a list whose block doesn't hold its elements, or isn't zeros past its count", at);
        return 0;
    }
    *v = (purr_intake_list_at){.elements = (const uint8_t *)(b + 1), .where = where};
    return b->a;
}

// A map's entries and index hold together as purr/map.h has them: what its lookups, adds and removes go round
// until they find (a slot that's empty, a live entry's slot) is there, and each live entry is one slot's. Where a
// key's slot is by its hash isn't checked: a key there isn't found, which reads no memory but the map's.
uint32_t purr_intake_map(purr_intake *in, const purr_map *m, const uint32_t where, const uint32_t entry_size, purr_intake_list_at *v)
{
    *v = (purr_intake_list_at){0};
    if (!in->ok) return 0;
    purr_intake_list_at entries, index;
    const uint32_t n = purr_intake_list(in, m->entries.at, where, entry_size, &entries);
    const uint32_t slots = purr_intake_list(in, m->index.at, where, sizeof(uint32_t), &index);
    if (!in->ok) return 0;
    if (entry_size < sizeof(int64_t) || m->last_order < 0 || m->last_order == INT64_MAX) {
        purr_intake_refuse(in, "a map whose last order is none an entry can follow", m->entries.at);
        return 0;
    }
    // Each entry's order after the one before, live or dead, none past the last
    uint64_t live = 0, last = 0;
    for (uint32_t i = 0; i < n; i++) {
        int64_t order;
        memcpy(&order, purr_intake_at(&entries, i, entry_size), sizeof order);
        const uint64_t magnitude = order < 0 ? 0u - (uint64_t)order : (uint64_t)order;
        if (!order || magnitude <= last || magnitude > (uint64_t)m->last_order) {
            purr_intake_refuse(in, "a map whose entries' orders aren't in order", m->entries.at);
            return 0;
        }
        last = magnitude;
        live += order > 0;
    }
    if (live != m->live || (!slots && live) || (slots & (slots - 1u))) {
        purr_intake_refuse(in, "a map whose count or index doesn't fit its entries", m->entries.at);
        return 0;
    }
    uint64_t *seen = slots ? purr_alloc_zeroed(((size_t)n + 63u) / 64u + 1u, sizeof *seen) : NULL;
    uint32_t used = 0;
    for (uint32_t s = 0; s < slots && in->ok; s++) {
        uint32_t e;
        memcpy(&e, purr_intake_at(&index, s, sizeof e), sizeof e);
        if (!e) continue;
        int64_t order = 0;
        if (e <= n) memcpy(&order, purr_intake_at(&entries, e - 1u, entry_size), sizeof order);
        if (e > n || order <= 0 || (seen[(e - 1u) / 64u] >> ((e - 1u) % 64u) & 1u)) {
            purr_intake_refuse(in, "a map whose index doesn't name each live entry once", m->index.at);
            break;
        }
        seen[(e - 1u) / 64u] |= UINT64_C(1) << ((e - 1u) % 64u);
        used++;
    }
    free(seen);
    if (in->ok && slots && (used != live || used >= slots)) {
        purr_intake_refuse(in, "a map whose index doesn't name each live entry once, with an empty slot", m->index.at);
    }
    if (!in->ok) return 0;
    *v = entries;
    return n;
}

// A grid type's chunk's class in a heap: 16 << class bytes, as many as its cells or more (grid.c's chunk_class).
static uint32_t chunk_class(const purr_grid_shape *s)
{
    uint32_t c = 0;
    while ((16u << c) < purr_grid_chunk_bytes(s)) c++;
    return c;
}

// A directory as grid.c makes and changes one (and pack.c, for the pack's): its records and table in its block,
// room for a record at least (a grid adds one where there's room, and doubles its room when there's none), as
// many records as there's room for, its size as purr_grid_new leaves one, its table by chunk index where its size
// is on every axis and lists PURR_GRID_FLAT_MOST chunks at most, hashed otherwise (a power of two of slots, one at
// least empty, as a lookup goes round until it finds one), each record one slot's, and each record's chunk a block
// of the grid's heap that nothing else names (or the pack's, for the pack's grid). A chunk's header is cells, so
// its block is told as one handed out by its mark alone (purr/heap.h, A grid's chunk).
void purr_intake_grid(purr_intake *in, const purr_handle at, const uint32_t where, const purr_grid_shape *s)
{
    if (!at || !in->ok) return;
    uint64_t room;
    purr_intake_block k;
    const purr_block *b = value_at(in, at, where, &room, &k);
    if (!b) return;
    const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(b + 1);
    if (room < sizeof *d
        || sizeof *d + (uint64_t)d->room * sizeof(purr_grid_record) + (uint64_t)d->slots * sizeof(uint32_t) > room
        || !d->room || d->records > d->room || d->dims != s->dims) {
        purr_intake_refuse(in, "a grid whose directory doesn't fit its block or its type", at);
        return;
    }
    // Its chunks along each axis, and all told: a count past PURR_GRID_FLAT_MOST is left there, never multiplied
    // again, so no product of three axes of up to 2^31 cells wraps round to a small one
    bool sized = true, made = true;
    uint32_t along[3] = {1u, 1u, 1u};
    uint64_t total = 1;
    for (uint32_t i = 0; i < 3; i++) {
        if (i >= s->dims) {
            made = made && d->size[i] == 0;
            continue;
        }
        made = made && d->size[i] >= 0;
        sized = sized && d->size[i] > 0;
        along[i] = (uint32_t)(((uint64_t)(uint32_t)d->size[i] + (1u << s->shift[i]) - 1u) >> s->shift[i]);
        if (total <= PURR_GRID_FLAT_MOST) total *= along[i];
    }
    const bool flat = sized && total <= PURR_GRID_FLAT_MOST;
    if (!made || d->flat != (uint32_t)flat) {
        purr_intake_refuse(in, "a grid whose size or kind of table is none a grid has", at);
        return;
    }
    if (flat) { // At most PURR_GRID_FLAT_MOST slots, so a record's place below works out 32 bits wide as it is
        if ((uint32_t)d->chunks[0] != along[0] || (uint32_t)d->chunks[1] != along[1] || (uint32_t)d->chunks[2] != along[2]
            || d->slots != total) {
            purr_intake_refuse(in, "a grid whose table by chunk doesn't fit its size", at);
            return;
        }
    } else if (!d->slots || (d->slots & (d->slots - 1u)) || d->room >= d->slots) {
        purr_intake_refuse(in, "a grid whose hashed table isn't a power of two with room to spare", at);
        return;
    }
    const purr_grid_record *records = purr_grid_records(d);
    const uint32_t *table = purr_grid_table(d);
    uint64_t *seen = purr_alloc_zeroed(((size_t)d->records + 63u) / 64u + 1u, sizeof *seen);
    uint32_t used = 0;
    for (uint32_t t = 0; t < d->slots; t++) {
        const uint32_t e = table[t];
        if (!e) continue;
        if (e > d->records || (seen[(e - 1u) / 64u] >> ((e - 1u) % 64u) & 1u)) {
            used = UINT32_MAX;
            break;
        }
        seen[(e - 1u) / 64u] |= UINT64_C(1) << ((e - 1u) % 64u);
        used++;
    }
    free(seen);
    if (used != d->records) {
        purr_intake_refuse(in, "a grid whose table doesn't name each chunk once", at);
        return;
    }
    const uint32_t bytes = purr_grid_chunk_bytes(s), size_class = chunk_class(s);
    for (uint32_t r = 0; r < d->records && in->ok; r++) {
        const purr_grid_record *rec = &records[r];
        if (d->flat) { // Its slot is its chunk's place, as a directory that grows puts it there again
            const int32_t *c = rec->chunk;
            if ((uint32_t)c[0] >= (uint32_t)d->chunks[0] || (uint32_t)c[1] >= (uint32_t)d->chunks[1] || (uint32_t)c[2] >= (uint32_t)d->chunks[2]
                || table[((uint32_t)c[2] * (uint32_t)d->chunks[1] + (uint32_t)c[1]) * (uint32_t)d->chunks[0] + (uint32_t)c[0]] != r + 1u) {
                purr_intake_refuse(in, "a grid whose chunk isn't at its place in its table", at);
                return;
            }
        }
        if (!k.b) {
            if (rec->block < PURR_PACK_BASE || rec->block % 8u || !purr_pack_span(rec->block, bytes)) {
                purr_intake_refuse(in, "a grid of the pack's whose chunk is past the pack", at);
            }
            continue;
        }
        purr_intake_block chunk;
        if (!purr_intake_take_in(in, k.heap, k.number, rec->block, false, &chunk)) return;
        if (chunk.size_class != size_class) purr_intake_refuse(in, "a grid's chunk of another size than its type's", rec->block);
    }
}
