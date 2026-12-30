#include "purr/carry.h"

#include <stdlib.h>
#include <string.h>

#include "purr/intake.h"
#include "purr/net.h"
#include "purr/pack.h"

// See purr/carry.h.

struct purr_carry {
    purr_heaps was; // The old world's, read alone
    purr_heaps now; // ...and a copy to change, which shares the pages nothing changes
    purr_intake in; // Over `was`: each block named once
    purr_intake over; // The same for what's copied, once something is: each named once by one copy
    uint32_t copying; // How many copies are being made, one in another
    uint32_t there;   // ...and whose
    purr_heaps *kept[PURR_WORLD_HEAPS]; // This thread's, given back at the end
};

static void let_go(purr_carry *c)
{
    purr_text_put_back(c->kept);
    (void)purr_intake_end(&c->in, NULL);
    if (c->over.heaps) (void)purr_intake_end(&c->over, NULL);
    purr_heaps_free(&c->now);
    purr_heaps_free(&c->was);
    free(c);
}

static purr_carry *carry_begin(const void *heaps, const uint32_t size)
{
    purr_carry *c = purr_alloc_zeroed(1, sizeof *c);
    purr_text_keep(c->kept);
    purr_reader r = {heaps, size, 0, false};
    if (!purr_heaps_unpack(&c->was, &r) || r.at != size) {
        let_go(c);
        return NULL;
    }
    purr_heaps_copy(&c->now, &c->was);
    // Whichever world it is, its handles say so, and this thread's code finds its blocks in the copy
    purr_text_use(&c->now, &c->now);
    purr_pack_use();
    purr_intake_begin(&c->in, &c->was);
    if (c->in.ok) return c;
    let_go(c);
    return NULL;
}

static bool zeros(const uint8_t *p, const uint32_t n)
{
    uint8_t any = 0;
    for (uint32_t i = 0; i < n; i++) any |= p[i];
    return any == 0;
}

// Where what's made of the value at `at` goes: where that was, or for one that's an asset's, its owner's
static uint32_t made_where(const purr_carry *c, const purr_handle at, const uint32_t where)
{
    if (c->copying) return c->there;
    return at && purr_handle_where(at) != PURR_IN_SCRATCH ? purr_handle_where(at) : where;
}

static purr_intake *reads(purr_carry *c)
{
    return c->copying ? &c->over : &c->in;
}

static uint32_t carry_copies(purr_carry *c, const bool on, const uint32_t there)
{
    const uint32_t before = c->there;
    c->there = there;
    if (on && !c->over.heaps) {
        purr_intake_begin(&c->over, &c->was);
        c->over.keeps = true;
    }
    c->copying += on ? 1u : (uint32_t)-1;
    if (!c->copying) purr_intake_forget(&c->over);
    return before;
}

static bool carry_text(purr_carry *c, purr_handle *at, const uint32_t where)
{
    purr_intake *in = reads(c);
    purr_intake_text(in, *at, where);
    if (!in->ok) return false;
    purr_text t = {*at};
    if (t.at && !purr_pack_holds(t.at)) purr_text_own(&t, c->there);
    *at = t.at;
    return true;
}

static bool carry_list(purr_carry *c, purr_handle *at, const uint32_t where, const uint32_t from, const uint32_t to,
                       const bool plain, const purr_carry_each each, void *context)
{
    if (!*at) return true;
    purr_intake *in = reads(c);
    purr_intake_list_at v;
    uint32_t n = purr_intake_list(in, *at, where, from, &v);
    if (!in->ok) return false;
    if (v.where == PURR_IN_SCRATCH && !plain) n = 0;
    const uint32_t there = made_where(c, *at, where);
    purr_list made = {0};
    if (n) {
        purr_list_resize(&made, (int32_t)n, to, there);
        void *element = purr_alloc_zeroed(1, to);
        for (uint32_t i = 0; i < n; i++) {
            memset(element, 0, to);
            (void)each(context, element, purr_intake_at(&v, i, from));
            memcpy(purr_list_at_mut(made, (int32_t)i, to), element, to);
        }
        free(element);
    }
    purr_list old = {*at};
    if (!c->copying) purr_list_release(&old, there);
    *at = made.at;
    return in->ok;
}

static bool carry_map(purr_carry *c, purr_map *m, const uint32_t where, const uint32_t from, const purr_map_kind *to,
                      const bool text, const bool plain, const purr_carry_each each, void *context)
{
    purr_intake *in = reads(c);
    purr_intake_list_at v;
    uint32_t n = purr_intake_map(in, m, where, from, &v);
    if (!in->ok) return false;
    if (v.where == PURR_IN_SCRATCH && !plain) n = 0;
    const uint32_t there = made_where(c, m->entries.at, where);
    purr_map made = {0};
    uint8_t *entry = purr_alloc_zeroed(1, to->entry_size);
    for (uint32_t i = 0; i < n && in->ok; i++) {
        const void *old = purr_intake_at(&v, i, from);
        if (!purr_map_live(old)) continue;
        memset(entry, 0, to->entry_size);
        if (!each(context, entry, old)) continue;
        const void *key = entry + to->key_offset;
        purr_str said;
        if (text) {
            const purr_text kept = *(const purr_text *)key;
            if (!c->copying) purr_intake_text(in, kept.at, where); // (One that's copied was read as it was)
            if (!in->ok) break;
            said = purr_text_view(kept);
            key = &said;
        }
        if (purr_map_find(made, to, key) >= 0) continue;
        int64_t order;
        memcpy(&order, old, sizeof order);
        made.last_order = order - 1; // Its own again, as the next one's
        bool added;
        void *slot = purr_map_insert(&made, to, key, there, &added);
        if (!slot) break;
        memcpy(entry, &order, sizeof order);
        memcpy(slot, entry, to->entry_size);
    }
    free(entry);
    if (!in->ok) return false;
    made.last_order = m->last_order;
    purr_map old = *m;
    if (!c->copying) {
        purr_list_release(&old.entries, made_where(c, old.entries.at, where));
        purr_list_release(&old.index, made_where(c, old.index.at, where));
    }
    *m = made;
    return true;
}

static bool carry_grid(purr_carry *c, purr_handle *at, const uint32_t where, const purr_grid_shape *from,
                       const purr_grid_shape *to, const purr_carry_each each, void *context)
{
    if (!*at) return true;
    purr_intake *in = reads(c);
    purr_intake_grid(in, *at, where, from);
    if (!in->ok) return false;
    if (purr_pack_holds(*at)) { // The pack's, which a world's field doesn't keep (purr_grid_own)
        *at = 0;
        return true;
    }
    const uint32_t there = made_where(c, *at, where);
    const purr_heap *heap = purr_heaps_read(&c->was, *at);
    const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(purr_heap_block(heap, purr_handle_offset(*at)) + 1);
    const uint64_t mark = purr_scratch_mark();
    purr_grid made = purr_grid_new(to->dims, d->size[0], d->size[1], d->size[2]);
    purr_grid_own(&made, to, there);
    purr_scratch_reset(mark);
    uint8_t *cell = purr_alloc_zeroed(1, to->cell);
    for (uint32_t r = 0; r < d->records; r++) {
        const purr_grid_record *record = &purr_grid_records(d)[r];
        const uint8_t *cells = purr_grid_chunk_at(heap, record->block);
        const uint32_t count = purr_grid_chunk_bytes(from) / from->cell;
        for (uint32_t i = 0; i < count; i++) {
            const uint8_t *old = cells + (size_t)i * from->cell;
            if (zeros(old, from->cell)) continue;
            memset(cell, 0, to->cell);
            (void)each(context, cell, old);
            if (zeros(cell, to->cell)) continue;
            const uint32_t in[3] = {i & ((1u << from->shift[0]) - 1u), i >> from->shift[0] & ((1u << from->shift[1]) - 1u),
                                    i >> (from->shift[0] + from->shift[1])};
            int32_t p[3];
            for (int k = 0; k < 3; k++) p[k] = (int32_t)(((uint32_t)record->chunk[k] << from->shift[k]) + in[k]);
            void *put = purr_grid_poke(&made, p[0], p[1], p[2], to, true, there);
            if (put) memcpy(put, cell, to->cell);
        }
    }
    free(cell);
    purr_grid old = {*at};
    if (!c->copying) purr_grid_release(&old, from, there);
    *at = made.at;
    return true;
}

static uint32_t carry_size(purr_carry *c)
{
    purr_heaps_flush(&c->now);
    purr_heaps_settle(&c->now);
    return purr_heaps_packed_size(&c->now);
}

static void carry_end(purr_carry *c, void *bytes)
{
    if (bytes) {
        purr_writer w = {bytes, purr_heaps_packed_size(&c->now), 0, false, false};
        purr_heaps_pack(&c->now, &w);
    }
    let_go(c);
}

const purr_carry_api purr_carry_heaps = {carry_begin, carry_copies, carry_text, carry_list, carry_map, carry_grid, carry_size, carry_end};
