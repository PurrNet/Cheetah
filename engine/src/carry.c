#include "purr/carry.h"

#include <stdlib.h>
#include <string.h>

#include "purr/intake.h"
#include "purr/net.h"
#include "purr/pack.h"
#include "purr/store.h"

// See purr/carry.h.

// Heaps that values are copied out of, each block named once by one copy (and by each in that one)
typedef struct copied_from {
    const purr_heaps *heaps;
    purr_intake in;
    // Those of the owners the new build hasn't, by themselves: a type whose objects it has as plain values
    purr_heaps_other *others;
    purr_intake *others_in;
    uint32_t others_count;
} copied_from;

struct purr_carry {
    purr_heaps was; // The old world's, read alone
    purr_heaps now; // ...and a copy to change, which shares the pages nothing changes
    purr_intake in; // Over `was`: each block named once
    copied_from over; // The same for what's copied, once something is
    purr_heaps match; // The match's beside it, for local state (carry_beside), and what's copied out of those
    copied_from theirs;
    uint32_t copying; // How many copies are being made, one in another
    uint32_t *named;  // ...and what each of those intakes had named as each began 
    uint32_t named_room;
    uint32_t there;   // ...and whose
    purr_heaps *kept[PURR_WORLD_HEAPS]; // This thread's, given back at the end
    purr_store *stores, *stores_kept; // Which key each object that was said has: `store_count`, and what's beside each; and this thread's
    uint32_t store_count;
};

static void copies_begin(copied_from *f, const purr_heaps *heaps)
{
    f->heaps = heaps;
    purr_intake_begin(&f->in, heaps);
    f->in.keeps = true;
    f->others_in = purr_alloc_zeroed(f->others_count + 1u, sizeof *f->others_in);
    for (uint32_t i = 0; i < f->others_count; i++) {
        purr_intake_begin(&f->others_in[i], &f->others[i].heaps);
        f->others_in[i].keeps = true;
    }
}

// How many intakes that is; what each has named, into `named`; and back to that
static uint32_t copies_intakes(const copied_from *f)
{
    return f->heaps ? 1u + f->others_count : 0u;
}

static uint32_t *copies_named(const copied_from *f, uint32_t *named)
{
    for (uint32_t i = 0; i < copies_intakes(f); i++) *named++ = i ? f->others_in[i - 1u].names_count : f->in.names_count;
    return named;
}

static const uint32_t *copies_forget(copied_from *f, const uint32_t *named)
{
    for (uint32_t i = 0; i < copies_intakes(f); i++) purr_intake_forget(i ? &f->others_in[i - 1u] : &f->in, *named++);
    return named;
}

static void copies_end(copied_from *f)
{
    if (f->heaps) (void)purr_intake_end(&f->in, NULL);
    for (uint32_t i = 0; i < f->others_count; i++) {
        if (f->heaps) (void)purr_intake_end(&f->others_in[i], NULL);
        purr_heaps_free(&f->others[i].heaps);
    }
    free(f->others_in);
    free(f->others);
}

static void let_go(purr_carry *c)
{
    purr_text_put_back(c->kept);
    purr_stores_use(c->stores_kept);
    for (uint32_t i = 0; i < c->store_count; i++) free(c->stores[c->store_count + i].lent);
    free(c->stores);
    (void)purr_intake_end(&c->in, NULL);
    copies_end(&c->over);
    copies_end(&c->theirs);
    free(c->named);
    purr_heaps_free(&c->match);
    purr_heaps_free(&c->now);
    purr_heaps_free(&c->was);
    free(c);
}

static purr_carry *carry_begin(const void *heaps, const uint32_t size)
{
    purr_carry *c = purr_alloc_zeroed(1, sizeof *c);
    purr_text_keep(c->kept);
    c->stores_kept = purr_active_stores;
    purr_reader r = {heaps, size, 0, false};
    if (!purr_heaps_unpack_others(&c->was, &r, &c->over.others, &c->over.others_count) || r.at != size) {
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

// Where the value at `at` is read, a field of the owner `where`: which heaps, and what it's called there
typedef struct old_place {
    const purr_heaps *heaps;
    purr_intake *in;
    purr_handle at;
    uint32_t where;
} old_place;

static old_place read_at(purr_carry *c, const purr_handle at, const uint32_t where)
{
    old_place p = {&c->was, &c->in, at, where};
    if (!c->copying) return p;
    copied_from *f = c->theirs.heaps && at && purr_handle_world(at) == PURR_IN_MATCH ? &c->theirs : &c->over;
    p.heaps = f->heaps;
    p.in = &f->in;
    const uint32_t id = where >> PURR_WHERE_HEAP_SHIFT & (PURR_HEAP_IDS - 1u);
    for (uint32_t i = 0; i < f->others_count; i++) {
        if (f->others[i].id != id || !at || purr_pack_holds(at)) continue;
        p.heaps = &f->others[i].heaps;
        p.in = &f->others_in[i];
        p.at = at ^ id; // It's the first heap there. (A handle with another id is refused, as anywhere)
        p.where = where & ~((PURR_HEAP_IDS - 1u) << PURR_WHERE_HEAP_SHIFT);
    }
    return p;
}

static bool carry_beside(purr_carry *c, const void *heaps, const uint32_t size)
{
    purr_reader r = {heaps, size, 0, false};
    if (c->theirs.heaps || !purr_heaps_unpack_others(&c->match, &r, &c->theirs.others, &c->theirs.others_count) || r.at != size) return false;
    copies_begin(&c->theirs, &c->match);
    return c->theirs.in.ok;
}

static uint32_t carry_copies(purr_carry *c, const bool on, const uint32_t there)
{
    const uint32_t before = c->there;
    c->there = there;
    if (on && !c->over.heaps) copies_begin(&c->over, &c->was);
    const uint32_t intakes = copies_intakes(&c->over) + copies_intakes(&c->theirs);
    if (!on) {
        c->copying--;
        (void)copies_forget(&c->theirs, copies_forget(&c->over, c->named + (size_t)c->copying * intakes));
        return before;
    }
    if (c->copying == c->named_room) {
        c->named = purr_realloc(c->named, (size_t)c->named_room * intakes * sizeof *c->named, ((size_t)c->named_room * 2u + 8u) * intakes * sizeof *c->named);
        c->named_room = c->named_room * 2u + 8u;
    }
    (void)copies_named(&c->theirs, copies_named(&c->over, c->named + (size_t)c->copying * intakes));
    c->copying++;
    return before;
}

static bool carry_text(purr_carry *c, purr_handle *at, const uint32_t where)
{
    const old_place p = read_at(c, *at, where);
    purr_intake_text(p.in, p.at, p.where);
    if (!p.in->ok) return false;
    if (!*at || purr_pack_holds(*at)) return true;
    purr_text made = {0};
    purr_text_set(&made, purr_text_read(p.heaps, (purr_text){p.at}), c->there);
    *at = made.at;
    return true;
}

static bool carry_list(purr_carry *c, purr_handle *at, const uint32_t where, const uint32_t from, const uint32_t to,
                       const bool plain, const purr_carry_each each, void *context)
{
    if (!*at) return true;
    const old_place p = read_at(c, *at, where);
    purr_intake *in = p.in;
    purr_intake_list_at v;
    uint32_t n = purr_intake_list(in, p.at, p.where, from, &v);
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
    const old_place p = read_at(c, m->entries.at, where), index = read_at(c, m->index.at, where);
    purr_intake *in = p.in;
    purr_map read = *m;
    read.entries.at = p.at;
    read.index.at = index.at;
    purr_intake_list_at v;
    uint32_t n = purr_intake_map(in, &read, p.where, from, &v);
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
    const old_place p = read_at(c, *at, where);
    purr_intake *in = p.in;
    purr_intake_grid(in, p.at, p.where, from);
    if (!in->ok) return false;
    if (purr_pack_holds(*at)) { // The pack's, which a world's field doesn't keep (purr_grid_own)
        *at = 0;
        return true;
    }
    const uint32_t there = made_where(c, *at, where);
    const purr_heap *heap = purr_heaps_read(p.heaps, p.at);
    const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(purr_heap_block(heap, purr_handle_offset(p.at)) + 1);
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

static void carry_object(purr_carry *c, const uint32_t store, const uint32_t id, const uint64_t key)
{
    if (store >= c->store_count) {
        const uint32_t count = store + 1u;
        purr_store *const more = purr_alloc_zeroed((size_t)count * 2u, sizeof *more);
        for (uint32_t i = 0; i < count; i++) {
            if (i < c->store_count) more[count + i] = c->stores[c->store_count + i];
            more[i].local = &more[count + i];
        }
        free(c->stores);
        c->stores = more;
        c->store_count = count;
        purr_stores_use(more);
    }
    if (id) purr_objects_told(&c->stores[c->store_count + store], id, key);
}

const purr_carry_api purr_carry_heaps = {carry_begin, carry_copies, carry_text, carry_list, carry_map, carry_grid, carry_size, carry_end, carry_beside, carry_object};
