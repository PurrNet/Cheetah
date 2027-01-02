#include "purr/drawn_links.h"

#include <string.h>

#include "purr/text.h"

// A map to read, its lists found once: nothing changes it meanwhile
typedef struct map_read {
    purr_list_view entries, index;
    const purr_map_kind *kind;
    uint32_t live;
} map_read;

static map_read map_to_read(const purr_map m, const purr_heaps *heap, const purr_map_kind *k)
{
    map_read r = {.kind = k, .live = m.live};
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];
    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)heap;
    purr_list_view_find(&r.entries, m.entries, k->entry_size);
    purr_list_view_find(&r.index, m.index, sizeof(uint32_t));
    purr_world_heaps[PURR_IN_MATCH] = match;
    return r;
}

static const void *entry_of(map_read *m, const purr_entity e)
{
    if (!m->live || !m->index.count || purr_entity_is_null(e)) return NULL;
    const uint32_t mask = m->index.count - 1u;
    for (uint32_t s = m->kind->hash_probe(&e) & mask;; s = (s + 1u) & mask) {
        const uint32_t *slot = purr_list_view_at(&m->index, s, sizeof *slot);
        const uint32_t number = slot ? *slot : 0u;
        if (!number) return NULL;
        const uint8_t *entry = purr_list_view_at(&m->entries, number - 1u, m->kind->entry_size);
        if (purr_map_live(entry) && m->kind->equal(entry + m->kind->key_offset, &e)) return entry;
    }
}

static purr_entity key_of(const map_read *m, const void *entry)
{
    purr_entity e;
    memcpy(&e, (const uint8_t *)entry + m->kind->key_offset, sizeof e);
    return e;
}

// Calls `each` with every entity that may have something else in `b` than in `a`, some more than once
static void differing(map_read *a, map_read *b, void (*each)(void *context, purr_entity e), void *context)
{
    const uint32_t size = a->kind->entry_size, from = a->kind->key_offset;
    const uint32_t most = a->entries.count > b->entries.count ? a->entries.count : b->entries.count;
    for (uint32_t i = 0; i < most;) {
        const uint32_t run = purr_list_view_shared(&a->entries, &b->entries, i, size);
        if (run) {
            i += run;
            continue;
        }
        const uint8_t *x = purr_list_view_at(&a->entries, i, size), *y = purr_list_view_at(&b->entries, i, size);
        i++;
        if (!purr_map_live(x)) x = NULL;
        if (!purr_map_live(y)) y = NULL;
        if (x && y && !memcmp(x + from, y + from, size - from)) continue;
        if (x) each(context, key_of(a, x));
        if (y) each(context, key_of(b, y));
    }
}

// ---------------------------------------------------------------------------
// Links

enum {
    LISTED = 1, // It is in `differ`
    ROOTED = 2, // It would be under itself, and is under none
    SETTLED = 4,
    PASSED = 8,
    EARLIER = 16,
};

typedef struct joined {
    const purr_drawn *d;
    map_read predicted, confirmed;
    purr_map *drawn;
    const purr_map_kind *kind;
    uint8_t *marks; // By the drawn entities' slots
    uint32_t slots;
    uint8_t none;        // The mark of one that isn't drawn
    purr_entity *differ; // Whoever has other links in one of the two worlds than in the other
    uint32_t count, room;
} joined;

static purr_links links_in(map_read *m, const purr_entity e)
{
    const purr_links_entry *entry = entry_of(m, e);
    return entry ? entry->links : (purr_links){0};
}

static uint8_t *mark_of(joined *j, const purr_entity e)
{
    const uint32_t slot = purr_entity_slot_index(j->d->entities, e);
    j->none = 0;
    return slot < j->slots ? &j->marks[slot] : &j->none;
}

static void note(void *context, const purr_entity e)
{
    joined *j = context;
    uint8_t *mark = mark_of(j, e);
    if (*mark & LISTED) return;
    const purr_links a = links_in(&j->predicted, e), b = links_in(&j->confirmed, e);
    if (!memcmp(&a, &b, sizeof a)) return; // (Only its place in the map is another)
    *mark |= LISTED;
    if (j->count == j->room) {
        const uint32_t room = j->room * 2u + 64u;
        purr_entity *more = purr_scratch_memory((size_t)room * sizeof *more);
        if (j->count) memcpy(more, j->differ, (size_t)j->count * sizeof *more);
        j->differ = more;
        j->room = room;
    }
    j->differ[j->count++] = e;
}

static int side_of(const joined *j, const purr_entity e)
{
    return purr_entity_is_null(e) ? PURR_DRAWN_GONE : j->d->side(j->d->world, e);
}

// What `e` is under in the world drawn
static purr_entity parent_of(joined *j, const purr_entity e, const int side)
{
    if (side == PURR_DRAWN_GONE || *mark_of(j, e) & ROOTED) return (purr_entity){0};
    const purr_entity parent = links_in(side == PURR_DRAWN_CONFIRMED ? &j->confirmed : &j->predicted, e).parent;
    return side_of(j, parent) == PURR_DRAWN_GONE ? (purr_entity){0} : parent;
}

// A ring is made of links of both worlds, as neither has one: two that were each put under the other. So it has one
// that only the confirmed world has, which is left out
static void cut_ring(joined *j, const purr_entity e)
{
    if (side_of(j, e) != PURR_DRAWN_CONFIRMED) return;
    if (purr_entity_equal(links_in(&j->predicted, e).parent, links_in(&j->confirmed, e).parent)) return;
    purr_entity at = parent_of(j, e, PURR_DRAWN_CONFIRMED);
    for (uint32_t left = j->slots; left && !purr_entity_is_null(at); left--) {
        if (purr_entity_equal(at, e)) {
            *mark_of(j, e) |= ROOTED;
            return;
        }
        at = parent_of(j, at, side_of(j, at));
    }
}

static purr_links links_now(const joined *j, const purr_entity e)
{
    const int32_t at = purr_map_find(*j->drawn, j->kind, &e);
    return at >= 0 ? ((const purr_links_entry *)purr_map_entry(*j->drawn, at, j->kind))->links : (purr_links){0};
}

static void put(joined *j, const purr_entity e, const purr_links n)
{
    const purr_links none = {0};
    if (!memcmp(&n, &none, sizeof n)) {
        const int32_t at = purr_map_find(*j->drawn, j->kind, &e);
        if (at >= 0) purr_map_erase(j->drawn, j->kind, at, PURR_IN_MATCH);
        return;
    }
    bool added;
    purr_links_entry *entry = purr_map_insert(j->drawn, j->kind, &e, PURR_IN_MATCH, &added);
    if (!entry) return;
    entry->child = e;
    entry->links = n;
}

// Has `next` come after `previous` among what is under `parent`
static void join(joined *j, const purr_entity parent, const purr_entity previous, const purr_entity next)
{
    purr_links n;
    if (purr_entity_is_null(previous)) {
        n = links_now(j, parent);
        n.first = next;
        put(j, parent, n);
    } else {
        n = links_now(j, previous);
        n.next = next;
        put(j, previous, n);
    }
    if (purr_entity_is_null(next)) return;
    n = links_now(j, next);
    n.previous = previous;
    put(j, next, n);
}

static void take_out(joined *j, const purr_entity e)
{
    purr_links n = links_now(j, e);
    if (purr_entity_is_null(n.parent)) return;
    join(j, n.parent, n.previous, n.next);
    n.parent = n.next = n.previous = (purr_entity){0};
    put(j, e, n);
}

// Whether `e` is drawn from the confirmed world, and under `parent`
static bool belongs(joined *j, const purr_entity e, const purr_entity parent)
{
    return side_of(j, e) == PURR_DRAWN_CONFIRMED && purr_entity_equal(parent_of(j, e, PURR_DRAWN_CONFIRMED), parent);
}

// The one before `e`, or after it, of those the confirmed world has there that are drawn as it has them. Those it passes
// are marked as `earlier`, or no longer
static purr_entity beside_marking(joined *j, purr_entity e, const purr_entity parent, const bool before, const uint8_t earlier, const bool on)
{
    for (uint32_t left = j->slots; left; left--) { // (In a sharded match, what a neighbour sent can lead round)
        const purr_links n = links_in(&j->confirmed, e);
        e = before ? n.previous : n.next;
        if (purr_entity_is_null(e) || belongs(j, e, parent)) return e;
        uint8_t *const mark = mark_of(j, e);
        *mark = (uint8_t)(on ? *mark | earlier : *mark & ~earlier);
    }
    return (purr_entity){0};
}

static purr_entity beside(joined *j, const purr_entity e, const purr_entity parent, const bool before)
{
    return beside_marking(j, e, parent, before, 0, true);
}

// Puts `e` after the one the confirmed world has before it, or first. Of the predicted ones beside it, which stay where
// the predicted ticks left them, it's after those the confirmed world has before it. False if it's there
static bool settle(joined *j, const purr_entity e, const purr_entity parent)
{
    purr_entity before = beside_marking(j, e, parent, true, EARLIER, true);
    bool found = false, wrong = false;
    purr_entity at = purr_entity_is_null(before) ? links_now(j, parent).first : links_now(j, before).next;
    for (uint32_t left = j->slots; left && !purr_entity_is_null(at); left--, at = links_now(j, at).next) {
        if (purr_entity_equal(at, e)) found = true;
        else if (belongs(j, at, parent)) break;
        else if (*mark_of(j, at) & EARLIER) {
            before = at;
            wrong = found;
        } else if (!found && purr_entity_equal(links_in(&j->confirmed, at).parent, parent)) wrong = true;
    }
    beside_marking(j, e, parent, true, EARLIER, false);
    if (found && !wrong) return false;
    take_out(j, e);
    const purr_entity next = purr_entity_is_null(before) ? links_now(j, parent).first : links_now(j, before).next;
    join(j, parent, before, e);
    join(j, parent, e, next);
    purr_links n = links_now(j, e);
    n.parent = parent;
    put(j, e, n);
    return true;
}

// Each goes by the one before it, so the first of those that may have to move is first, and where one moved, so may the
// one after it
static void settle_to(joined *j, const purr_entity e, const purr_entity parent)
{
    if (*mark_of(j, e) & SETTLED) return;
    purr_entity at = e;
    for (uint32_t left = j->slots; left; left--) {
        const purr_entity before = beside(j, at, parent, true);
        if (purr_entity_is_null(before) || (*mark_of(j, before) & (LISTED | SETTLED)) != LISTED) break;
        at = before;
    }
    bool reached = false;
    for (uint32_t left = j->slots; left && !purr_entity_is_null(at); left--) {
        const bool moved = settle(j, at, parent);
        *mark_of(j, at) |= SETTLED;
        reached |= purr_entity_equal(at, e);
        if (reached && !moved) return;
        at = beside(j, at, parent, false);
    }
}

// The one after `e`, which isn't drawn as the confirmed world has it, that is. None if it was asked for already
static purr_entity after(joined *j, purr_entity e, const purr_entity parent)
{
    for (uint32_t left = j->slots; left; left--) {
        uint8_t *mark = mark_of(j, e);
        if (*mark & PASSED) break;
        *mark |= PASSED;
        e = links_in(&j->confirmed, e).next;
        if (purr_entity_is_null(e) || belongs(j, e, parent)) return e;
    }
    return (purr_entity){0};
}

void purr_drawn_links(const purr_drawn *d, purr_map *drawn, const purr_map predicted, const purr_map confirmed, const purr_map_kind *k)
{
    joined j = {.d = d, .predicted = map_to_read(predicted, d->predicted_heap, k), .confirmed = map_to_read(confirmed, d->confirmed_heap, k),
                .drawn = drawn, .kind = k, .slots = purr_entity_slots_used(d->entities)};
    const uint64_t mark = purr_scratch_mark();
    j.marks = purr_scratch_memory(j.slots ? j.slots : 1u);
    memset(j.marks, 0, j.slots);
    differing(&j.predicted, &j.confirmed, note, &j);
    for (uint32_t i = 0; i < j.count; i++) cut_ring(&j, j.differ[i]);
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];
    purr_world_heaps[PURR_IN_MATCH] = d->heap;
    for (uint32_t i = 0; i < j.count; i++) {
        const purr_entity e = j.differ[i];
        if (!purr_entity_equal(links_now(&j, e).parent, parent_of(&j, e, side_of(&j, e)))) take_out(&j, e);
    }
    for (uint32_t i = 0; i < j.count; i++) {
        purr_entity e = j.differ[i];
        if (side_of(&j, e) == PURR_DRAWN_GONE) put(&j, e, (purr_links){0});
        // (Where it isn't drawn as confirmed, the one after it there has another before it)
        const purr_entity parent = links_in(&j.confirmed, e).parent;
        if (side_of(&j, parent) == PURR_DRAWN_GONE) continue;
        if (!belongs(&j, e, parent)) e = after(&j, e, parent);
        if (!purr_entity_is_null(e)) settle_to(&j, e, parent);
    }
    purr_world_heaps[PURR_IN_MATCH] = match;
    purr_scratch_reset(mark);
}

// ---------------------------------------------------------------------------
// Values

typedef struct chosen {
    const purr_drawn *d;
    map_read confirmed;
    purr_map *drawn;
    const purr_map_kind *kind;
} chosen;

static void choose(void *context, const purr_entity e)
{
    chosen *c = context;
    if (c->d->side(c->d->world, e) != PURR_DRAWN_CONFIRMED) return;
    const uint8_t *entry = entry_of(&c->confirmed, e);
    if (!entry) {
        const int32_t at = purr_map_find(*c->drawn, c->kind, &e);
        if (at >= 0) purr_map_erase(c->drawn, c->kind, at, PURR_IN_MATCH);
        return;
    }
    bool added;
    uint8_t *to = purr_map_insert(c->drawn, c->kind, &e, PURR_IN_MATCH, &added);
    if (to) memcpy(to + c->kind->key_offset, entry + c->kind->key_offset, c->kind->entry_size - c->kind->key_offset);
}

void purr_drawn_values(const purr_drawn *d, purr_map *drawn, const purr_map predicted, const purr_map confirmed, const purr_map_kind *k)
{
    map_read now = map_to_read(predicted, d->predicted_heap, k);
    chosen c = {.d = d, .confirmed = map_to_read(confirmed, d->confirmed_heap, k), .drawn = drawn, .kind = k};
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];
    purr_world_heaps[PURR_IN_MATCH] = d->heap;
    differing(&now, &c.confirmed, choose, &c);
    purr_world_heaps[PURR_IN_MATCH] = match;
}
