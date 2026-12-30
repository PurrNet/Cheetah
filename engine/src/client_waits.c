#include "purr/client_waits.h"

#include <stdlib.h>
#include <string.h>

#include "purr/page.h"
#include "purr/table.h"

// In a repair, times and clocks count from the world's own, which is short. In a whole projection they're as they are,
// so what a player is told of waits that didn't change is the same bytes at every tick, and needn't be read again.
//
// Bytes of an owner's name (purr_client_wait_game.name). A repair names a few of a player's entities, and one refused
// for two of a name has the whole projection sent, which has nothing to fall back on: its names are whole
#define NAME_BYTES 5u
#define NAME_BYTES_WHOLE 8u

// A wait's head in a section: its flags, its kind, its owner's name, its scene, when it started, its cause and its
// place. Its frame comes after every head, as its row is found or made once they're all read. One that's over is only
// its kind, its start and its cause: its owner may be over as well, or out of the player's sight
enum {
    OVER = 1u,
    OWNER_LAST = 2u,   // The entity the wait before it goes by
    OWNER_NAMED = 4u,  // ...or another, named here. Neither: the match itself
    OWNER = OWNER_LAST | OWNER_NAMED,
    SCENE_OWNERS = 8u, // What it spawns joins its owner's scene
    SCENE_GIVEN = 16u, // ...or another, given here
    SCENE = SCENE_OWNERS | SCENE_GIVEN,
    KEPT = 32u,        // Something kept its handle
};
#define HEAD_LEAST 11u // Flags, a kind, a clock and a cause

static uint64_t mix(uint64_t x)
{
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

static uint32_t kinds_of(const purr_client_wait_game *g) { return g->tables->count; }

static purr_table *table_of(const purr_client_wait_game *g, const void *world, const uint32_t kind)
{
    return (purr_table *)(uintptr_t)((const uint8_t *)world + g->tables->kinds[kind].table);
}

static const uint8_t *row_at(const purr_client_wait_game *g, const purr_table *t, const uint32_t kind, const uint32_t row)
{
    return purr_table_get(t, g->tables->kinds[kind].columns, row, 0);
}

static const purr_task *task_at(const purr_client_wait_game *g, const void *world, const uint32_t kind, const uint32_t row)
{
    return (const purr_task *)(const void *)row_at(g, table_of(g, world, kind), kind, row);
}

static uint64_t number_at(const uint8_t *row, const uint32_t offset)
{
    uint64_t v;
    memcpy(&v, row + offset, sizeof v);
    return v;
}

static uint64_t clock_of(const purr_client_wait_game *g, const void *world) { return number_at(world, (uint32_t)g->clock); }

static void *more(void *items, const uint32_t count, uint32_t *room, const size_t size)
{
    if (count < *room) return items;
    if (*room > UINT32_MAX / 2u) purr_out_of_memory();
    *room = *room ? *room * 2u : 32u;
    void *grown = realloc(items, (size_t)*room * size);
    if (!grown) purr_out_of_memory();
    return grown;
}

// ---------------------------------------------------------------------------
// Which waits differ

typedef struct entity_set {
    purr_entity *slots; // Open-addressed, null where unused
    uint32_t mask, count;
} entity_set;

static uint32_t set_home(const entity_set *s, const purr_entity e)
{
    return (uint32_t)mix(e.birth * 0x9e3779b97f4a7c15ull ^ e.lineage) & s->mask;
}

static entity_set set_of(const purr_entity *items, const uint32_t count)
{
    entity_set s = {0};
    if (!count) return s;
    uint64_t slots = 16u;
    while (slots < (uint64_t)count * 2u) slots *= 2u;
    s.slots = purr_alloc_zeroed(slots, sizeof *s.slots);
    s.mask = (uint32_t)(slots - 1u);
    s.count = count;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t at = set_home(&s, items[i]);
        while (!purr_entity_is_null(s.slots[at])) at = (at + 1u) & s.mask;
        s.slots[at] = items[i];
    }
    return s;
}

static bool set_has(const entity_set *s, const purr_entity e)
{
    if (!s->count || purr_entity_is_null(e)) return false;
    for (uint32_t at = set_home(s, e); !purr_entity_is_null(s->slots[at]); at = (at + 1u) & s->mask) {
        if (purr_entity_equal(s->slots[at], e)) return true;
    }
    return false;
}

// A wait that may differ, of one of the two worlds
typedef struct candidate {
    uint32_t kind, row;
    uint64_t born, path;
    uint32_t at, size; // What is told of it
    bool same;         // The other world has the very row
    bool told;
} candidate;

typedef struct candidates {
    candidate *items;
    uint32_t count, room;
} candidates;

// A world's waits, but those that can't differ from the other's: the same row in both, whose owner's part (and its
// scene's, and that of the entities it names) is the same too
static void collect(const purr_client_wait_game *g, const void *world, const void *other, const entity_set *touched, candidates *out)
{
    for (uint32_t kind = 0; kind < kinds_of(g); kind++) {
        const purr_client_wait_kind *k = &g->kinds[kind];
        const purr_columns *columns = g->tables->kinds[kind].columns;
        if (!k->told || !columns) continue;
        const purr_table *t = table_of(g, world, kind), *u = other ? table_of(g, other, kind) : NULL;
        const uint32_t both = !u ? 0u : t->count < u->count ? t->count : u->count, page = 1u << columns->shift;
        for (uint32_t row = 0; row < t->count; row++) {
            if (!(row & (page - 1u)) && row < both && !touched->count
                && purr_table_column(t, columns, row >> columns->shift, 0) == purr_table_column(u, columns, row >> columns->shift, 0)) {
                row = (both - row > page ? row + page : both) - 1u; // The two share the page
                continue;
            }
            const uint8_t *mine = row_at(g, t, kind, row);
            const purr_task *task = (const purr_task *)(const void *)mine;
            if (task->wake < 0) continue;
            bool same = false;
            if (row < both) {
                const uint8_t *theirs = row_at(g, u, kind, row);
                same = mine == theirs || memcmp(mine, theirs, k->size) == 0;
            }
            if (same && !(touched->count && (k->entities || set_has(touched, task->owner) || set_has(touched, task->scene)))) continue;
            out->items = more(out->items, out->count, &out->room, sizeof *out->items);
            out->items[out->count++] = (candidate){.kind = kind, .row = row, .born = number_at(mine, k->born),
                                                   .path = number_at(mine, k->path), .same = same};
        }
    }
}

// Which of them are told, and what is told of those that aren't the same in both
static void read_told(const purr_client_wait_game *g, const void *world, const purr_player_id recipient, candidates *l, purr_writer *bytes)
{
    if (!l->count) return;
    g->use(world);
    for (uint32_t i = 0; i < l->count; i++) {
        candidate *c = &l->items[i];
        c->told = g->told(world, c->kind, c->row, recipient);
        if (!c->told || c->same) continue;
        c->at = bytes->size;
        g->put(world, c->kind, c->row, bytes, 0);
        c->size = bytes->size - c->at;
    }
}

static int by_number(const uint64_t a, const uint64_t b) { return a < b ? -1 : a > b; }

static int identity_order(const uint32_t ak, const uint64_t ab, const uint64_t ap, const uint32_t bk, const uint64_t bb, const uint64_t bp)
{
    if (ak != bk) return ak < bk ? -1 : 1;
    return ab != bb ? by_number(ab, bb) : by_number(ap, bp);
}

static int candidate_order(const void *a, const void *b)
{
    const candidate *x = a, *y = b;
    return identity_order(x->kind, x->born, x->path, y->kind, y->born, y->path);
}

static int wait_order(const void *a, const void *b)
{
    const purr_client_wait *x = a, *y = b;
    if (x->owner.birth != y->owner.birth) return by_number(x->owner.birth, y->owner.birth);
    if (x->owner.lineage != y->owner.lineage) return by_number(x->owner.lineage, y->owner.lineage);
    if (x->born != y->born) return by_number(x->born, y->born);
    if (x->path != y->path) return by_number(x->path, y->path);
    return x->kind < y->kind ? -1 : x->kind > y->kind;
}

static void add_wait(const purr_client_wait_game *g, const void *world, const candidate *c, const uint8_t *bytes, const bool over,
                     const bool untold, purr_client_waits *out)
{
    const purr_task *task = task_at(g, world, c->kind, c->row);
    out->items = more(out->items, out->count, &out->room, sizeof *out->items);
    out->items[out->count++] = (purr_client_wait){
        .kind = c->kind, .row = c->row, .owner = task->owner, .scene = task->scene, .born = c->born, .path = c->path,
        .sum = over ? 0u : purr_hash(bytes + c->at, c->size), .over = over, .untold = untold};
}

void purr_client_waits_compare(const purr_client_wait_game *g, const void *world, const void *before, const purr_player_id recipient,
                               const purr_entity *touched, const uint32_t touched_count, purr_client_waits *out)
{
    *out = (purr_client_waits){0};
    entity_set set = set_of(touched, touched_count);
    candidates now = {0}, was = {0};
    collect(g, world, before, &set, &now);
    if (before) collect(g, before, world, &set, &was);
    free(set.slots);
    if (now.count || was.count) {
        purr_writer mine = {.grows = true}, theirs = {.grows = true};
        read_told(g, before, recipient, &was, &theirs);
        read_told(g, world, recipient, &now, &mine);
        g->use(world);
        if (now.count > 1u) qsort(now.items, now.count, sizeof *now.items, candidate_order);
        if (was.count > 1u) qsort(was.items, was.count, sizeof *was.items, candidate_order);
        for (uint32_t i = 0, k = 0; i < now.count || k < was.count;) {
            candidate *n = i < now.count ? &now.items[i] : NULL;
            const candidate *b = k < was.count ? &was.items[k] : NULL;
            const int order = !n ? 1 : !b ? -1 : candidate_order(n, b);
            i += order <= 0;
            k += order >= 0;
            if (order > 0) {
                if (b->told) add_wait(g, before, b, NULL, true, false, out);
                continue;
            }
            // (One the recipient isn't told now, and was, is left as it is there: it has its own)
            if (!n->told || (!order && b->told && (n->same || (n->size == b->size && memcmp(mine.data + n->at, theirs.data + b->at, n->size) == 0))))
                continue;
            if (n->same) { // Told now that it can be seen
                n->at = mine.size;
                g->put(world, n->kind, n->row, &mine, 0);
                n->size = mine.size - n->at;
            }
            add_wait(g, world, n, mine.data, false, !order && !b->told, out);
        }
        if (mine.overflow || theirs.overflow) purr_out_of_memory();
        free(mine.data);
        free(theirs.data);
        if (out->count > 1u) qsort(out->items, out->count, sizeof *out->items, wait_order);
    }
    free(now.items);
    free(was.items);
}

void purr_client_waits_free(purr_client_waits *l)
{
    free(l->items);
    *l = (purr_client_waits){0};
}

static uint64_t identity_name(const purr_client_wait *w) { return mix(mix(w->born * 0x9e3779b97f4a7c15ull ^ w->path) + w->kind); }

static uint32_t group_of(const purr_client_wait_game *g, const purr_client_wait *w, const uint32_t groups)
{
    const uint64_t name = purr_entity_is_null(w->owner) ? identity_name(w) : g->name(w->owner);
    return (uint32_t)(name >> 32) & (groups - 1u);
}

void purr_client_waits_sum(const purr_client_wait_game *g, const purr_client_waits *l, uint64_t *of, const uint32_t count)
{
    for (uint32_t i = 0; i < l->count; i++) {
        const purr_client_wait *w = &l->items[i];
        of[group_of(g, w, count)] += w->over ? mix(identity_name(w) ^ 0x6f766572ull) : mix(identity_name(w) + 0x9e3779b97f4a7c15ull * w->sum);
    }
}

void purr_client_waits_keep(const purr_client_wait_game *g, purr_client_waits *l, const uint8_t *apart, const uint32_t groups)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < l->count; i++) {
        const uint32_t group = group_of(g, &l->items[i], groups);
        if (apart[group >> 3] >> (group & 7u) & 1u) l->items[kept++] = l->items[i];
    }
    l->count = kept;
}

bool purr_client_waits_agreed(const purr_client_wait_game *g, const void *world, const uint32_t kind, const uint32_t row,
                              const purr_player_id recipient, const uint8_t *apart, const uint32_t groups)
{
    const purr_client_wait_kind *k = &g->kinds[kind];
    if (!k->told) return false;
    const uint8_t *at = row_at(g, table_of(g, world, kind), kind, row);
    const purr_client_wait w = {.kind = kind, .row = row, .owner = ((const purr_task *)(const void *)at)->owner,
                                .born = number_at(at, k->born), .path = number_at(at, k->path)};
    const uint32_t group = group_of(g, &w, groups);
    return !(apart[group >> 3] >> (group & 7u) & 1u) && g->told(world, kind, row, recipient);
}

void purr_client_waits_keep_told(purr_client_waits *l)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < l->count; i++) if (!l->items[i].untold) l->items[kept++] = l->items[i];
    l->count = kept;
}

// ---------------------------------------------------------------------------
// The section

// A wait among those that started at the same clock
typedef struct place {
    uint64_t born;
    uint32_t order; // Its own number in its world
    uint32_t item;  // The wait it is of a section, or UINT32_MAX
} place;

static int place_order(const void *a, const void *b)
{
    const place *x = a, *y = b;
    if (x->born != y->born) return by_number(x->born, y->born);
    return x->order < y->order ? -1 : x->order > y->order;
}

typedef struct row_item {
    uint32_t kind, row, item;
} row_item;

static int row_order(const void *a, const void *b)
{
    const row_item *x = a, *y = b;
    if (x->kind != y->kind) return x->kind < y->kind ? -1 : 1;
    return x->row < y->row ? -1 : x->row > y->row;
}

static int born_order(const void *a, const void *b) { return by_number(*(const uint64_t *)a, *(const uint64_t *)b); }

// How many told waits that started at the same clock come before each
static uint32_t *ranks_of(const purr_client_wait_game *g, const void *world, const purr_client_waits *l, const purr_player_id recipient)
{
    uint32_t *ranks = purr_alloc_zeroed(l->count, sizeof *ranks);
    uint64_t *borns = purr_alloc((size_t)l->count * sizeof *borns);
    row_item *rows = purr_alloc((size_t)l->count * sizeof *rows);
    uint32_t n = 0;
    for (uint32_t i = 0; i < l->count; i++) {
        if (l->items[i].over) continue;
        borns[n] = l->items[i].born;
        rows[n++] = (row_item){l->items[i].kind, l->items[i].row, i};
    }
    if (n > 1u) {
        qsort(borns, n, sizeof *borns, born_order);
        qsort(rows, n, sizeof *rows, row_order);
    }
    place *places = NULL;
    uint32_t count = 0, room = 0;
    for (uint32_t kind = 0; n && kind < kinds_of(g); kind++) {
        if (!g->kinds[kind].told || !g->tables->kinds[kind].columns) continue;
        const purr_table *t = table_of(g, world, kind);
        for (uint32_t row = 0; row < t->count; row++) {
            const uint8_t *at = row_at(g, t, kind, row);
            const purr_task *task = (const purr_task *)(const void *)at;
            const uint64_t born = number_at(at, g->kinds[kind].born);
            if (task->wake < 0 || !bsearch(&born, borns, n, sizeof *borns, born_order)) continue;
            const row_item key = {kind, row, 0};
            const row_item *mine = bsearch(&key, rows, n, sizeof *rows, row_order);
            if (!mine && !g->told(world, kind, row, recipient)) continue;
            places = more(places, count, &room, sizeof *places);
            places[count++] = (place){born, task->order, mine ? mine->item : UINT32_MAX};
        }
    }
    if (count > 1u) qsort(places, count, sizeof *places, place_order);
    for (uint32_t i = 0, first = 0; i < count; i++) {
        if (places[i].born != places[first].born) first = i;
        if (places[i].item != UINT32_MAX) ranks[places[i].item] = i - first;
    }
    free(places);
    free(rows);
    free(borns);
    return ranks;
}

void purr_client_waits_put(const purr_client_wait_game *g, const void *world, purr_client_waits *l, const purr_player_id recipient,
                           purr_writer *out, const int32_t now, const bool whole)
{
    purr_write_varint(out, l->count);
    if (!l->count) return;
    g->use(world);
    uint32_t *ranks = ranks_of(g, world, l, recipient);
    const uint64_t clock = clock_of(g, world);
    purr_entity last = {0};
    for (uint32_t i = 0; i < l->count; i++) {
        const purr_client_wait *w = &l->items[i];
        const bool owned = !w->over && !purr_entity_is_null(w->owner), known = owned && purr_entity_equal(w->owner, last);
        uint8_t flags = (uint8_t)((w->over ? OVER : 0u) | (known ? OWNER_LAST : owned ? OWNER_NAMED : 0u));
        if (!w->over && !purr_entity_is_null(w->scene))
            flags |= owned && purr_entity_equal(w->scene, g->scene(world, w->owner)) ? SCENE_OWNERS : SCENE_GIVEN;
        const uint32_t handle = g->kinds[w->kind].handle;
        if (!w->over && handle && number_at(row_at(g, table_of(g, world, w->kind), w->kind, w->row), handle)) flags |= KEPT;
        purr_write_u8(out, flags);
        purr_write_varint(out, w->kind);
        if (owned && !known) {
            const uint64_t name = g->name(w->owner);
            for (uint32_t k = 0; k < (whole ? NAME_BYTES_WHOLE : NAME_BYTES); k++) purr_write_u8(out, (uint8_t)(name >> (8u * k)));
            last = w->owner;
        }
        if (flags & SCENE_GIVEN) {
            purr_write_u64(out, w->scene.birth);
            purr_write_u64(out, w->scene.lineage);
        }
        purr_write_varint64(out, whole ? w->born : clock - w->born);
        purr_write_u64(out, w->path);
        if (!w->over) purr_write_varint(out, ranks[i]);
    }
    for (uint32_t i = 0; i < l->count; i++) if (!l->items[i].over) g->put(world, l->items[i].kind, l->items[i].row, out, whole ? 0 : now);
    free(ranks);
}

// A wait of a section as it's read
typedef struct told_wait {
    uint32_t kind, row; // Its row, or UINT32_MAX while the world has none
    uint32_t rank;
    uint32_t owner;     // Which of the section's names, or UINT32_MAX
    uint32_t order;     // What it had in this world, plus one; 0 for a new one
    uint8_t flags;
    purr_entity scene;
    uint64_t born, path;
} told_wait;

static int told_identity(const void *a, const void *b)
{
    const told_wait *x = *(told_wait *const *)a, *y = *(told_wait *const *)b;
    return identity_order(x->kind, x->born, x->path, y->kind, y->born, y->path);
}

static int told_place(const void *a, const void *b)
{
    const told_wait *x = *(told_wait *const *)a, *y = *(told_wait *const *)b;
    if (x->born != y->born) return by_number(x->born, y->born);
    return x->rank < y->rank ? -1 : x->rank > y->rank;
}

// A wait the world has that the section says nothing of
typedef struct own_wait {
    uint32_t order, kind, row;
} own_wait;

static int own_order(const void *a, const void *b)
{
    const uint32_t x = ((const own_wait *)a)->order, y = ((const own_wait *)b)->order;
    return x < y ? -1 : x > y;
}

// Gives the waits taken in their order: each among those that started at the same clock, after as many told ones as
// the section says. The rest keep theirs, but where one has to make room
static void place_told(const purr_client_wait_game *g, void *world, const purr_player_id recipient, told_wait **told, const uint32_t count)
{
    own_wait *own = NULL;
    uint32_t n = 0, room = 0;
    row_item *rows = purr_alloc((size_t)count * sizeof *rows);
    for (uint32_t i = 0; i < count; i++) rows[i] = (row_item){told[i]->kind, told[i]->row, i};
    if (count > 1u) {
        qsort(rows, count, sizeof *rows, row_order);
        qsort(told, count, sizeof *told, told_place);
    }
    for (uint32_t kind = 0; kind < kinds_of(g); kind++) {
        if (!g->tables->kinds[kind].columns) continue;
        const purr_table *t = table_of(g, world, kind);
        for (uint32_t row = 0; row < t->count; row++) {
            const purr_task *task = (const purr_task *)(const void *)row_at(g, t, kind, row);
            const row_item key = {kind, row, 0};
            if (task->wake < 0 || bsearch(&key, rows, count, sizeof *rows, row_order)) continue;
            own = more(own, n, &room, sizeof *own);
            own[n++] = (own_wait){task->order, kind, row};
        }
    }
    free(rows);
    if (n > 1u) qsort(own, n, sizeof *own, own_order);
    uint64_t next = 0, group = 0; // The least order the next may have, and the clock whose told waits `before` counts
    uint32_t before = 0;
    for (uint32_t i = 0, k = 0; i < n || k < count;) {
        const told_wait *t = k < count ? told[k] : NULL;
        const uint64_t born = i < n ? number_at(row_at(g, table_of(g, world, own[i].kind), own[i].kind, own[i].row), g->kinds[own[i].kind].born) : 0;
        if (t && t->born != group && (i == n || born >= t->born)) {
            group = t->born;
            before = 0;
        }
        const bool mine = i < n && (!t || born < t->born || (born == t->born && before < t->rank));
        const uint32_t kind = mine ? own[i].kind : t->kind, row = mine ? own[i].row : t->row;
        const uint32_t had = mine ? own[i].order : t->order ? t->order - 1u : 0u;
        if (mine) before += t && born == t->born && g->kinds[kind].told && g->told(world, kind, row, recipient);
        else before++;
        i += mine;
        k += !mine;
        const uint64_t order = had > next ? had : next;
        if (order >= UINT32_MAX) purr_out_of_memory();
        if (!mine || order != had) ((purr_task *)purr_table_cell(table_of(g, world, kind), g->tables->kinds[kind].columns, row, 0))->order = (uint32_t)order;
        next = order + 1u;
    }
    free(own);
    uint32_t last;
    memcpy(&last, (const uint8_t *)world + g->order, sizeof last);
    if (next > last) {
        last = (uint32_t)next;
        memcpy((uint8_t *)world + g->order, &last, sizeof last);
    }
}

// The heads, into `items`, with the owners' names. False: the bytes aren't any
static bool read_heads(const purr_client_wait_game *g, purr_reader *in, const uint64_t clock, const bool whole, told_wait *items,
                       const uint32_t count, uint64_t *names, uint32_t *named)
{
    const uint32_t bytes = whole ? NAME_BYTES_WHOLE : NAME_BYTES;
    for (uint32_t i = 0; i < count; i++) {
        told_wait *w = &items[i];
        const uint8_t flags = purr_read_u8(in);
        *w = (told_wait){.kind = purr_read_varint(in), .row = UINT32_MAX, .owner = UINT32_MAX, .flags = flags};
        if (in->failed || flags > (OVER | OWNER | SCENE | KEPT) || (flags & OWNER) == OWNER || (flags & SCENE) == SCENE
            || ((flags & OVER) && (flags & (OWNER | SCENE | KEPT))) || ((flags & SCENE_OWNERS) && !(flags & OWNER))
            || w->kind >= kinds_of(g) || !g->kinds[w->kind].told || !g->tables->kinds[w->kind].columns
            || ((flags & KEPT) && !g->kinds[w->kind].handle)) return false;
        if (flags & OWNER_NAMED) {
            uint64_t name = 0;
            for (uint32_t k = 0; k < bytes; k++) name |= (uint64_t)purr_read_u8(in) << (8u * k);
            w->owner = *named;
            names[(*named)++] = name;
        } else if (flags & OWNER_LAST) {
            if (!*named) return false;
            w->owner = *named - 1u;
        }
        if (flags & SCENE_GIVEN) {
            w->scene.birth = purr_read_u64(in);
            w->scene.lineage = purr_read_u64(in);
            if (purr_entity_is_null(w->scene)) return false;
        }
        const uint64_t at = purr_read_varint64(in);
        w->path = purr_read_u64(in);
        if (!(flags & OVER)) w->rank = purr_read_varint(in);
        // (One a machine's own run started after the world it's put back to is over by this world's clock)
        if (in->failed || (!(flags & OVER) && (whole ? !at || at > clock : at >= clock))) return false;
        w->born = whole ? at : clock - at;
    }
    return true;
}

bool purr_client_waits_take(const purr_client_wait_game *g, void *world, const purr_player_id recipient, purr_reader *in, const int32_t now,
                            const bool whole, const uint32_t went)
{
    const uint32_t count = purr_read_varint(in);
    if (in->failed || count > (in->size - in->at) / HEAD_LEAST) return false;
    if (!count && !whole) return true;
    g->use(world);
    told_wait *items = purr_alloc_zeroed(count + 1u, sizeof *items);
    told_wait **sorted = purr_alloc_zeroed(count + 1u, sizeof *sorted);
    uint64_t *names = purr_alloc_zeroed(count + 1u, sizeof *names);
    purr_entity *owners = purr_alloc_zeroed(count + 1u, sizeof *owners);
    uint32_t named = 0;
    bool ok = read_heads(g, in, clock_of(g, world), whole, items, count, names, &named)
        && (!named || g->find(world, names, named, whole ? NAME_BYTES_WHOLE : NAME_BYTES, owners));
    for (uint32_t i = 0; i < count; i++) sorted[i] = &items[i];
    if (count > 1u) qsort(sorted, count, sizeof *sorted, told_identity);
    for (uint32_t i = 1; ok && i < count; i++) ok = told_identity(&sorted[i - 1u], &sorted[i]) != 0;
    // The ones this world has already, by where they started
    for (uint32_t kind = 0; ok && kind < kinds_of(g); kind++) {
        if (!g->kinds[kind].told || !g->tables->kinds[kind].columns) continue;
        for (uint32_t row = 0; row < table_of(g, world, kind)->count; row++) {
            const uint8_t *at = row_at(g, table_of(g, world, kind), kind, row);
            const purr_task *task = (const purr_task *)(const void *)at;
            if (task->wake < 0) continue;
            told_wait key = {.kind = kind, .born = number_at(at, g->kinds[kind].born), .path = number_at(at, g->kinds[kind].path)};
            const told_wait *const find = &key;
            told_wait *const *found = count ? bsearch(&find, sorted, count, sizeof *sorted, told_identity) : NULL;
            if (found) {
                (*found)->row = row;
                (*found)->order = task->order + 1u;
            }
            if (found ? (*found)->flags & OVER : whole && g->told(world, kind, row, recipient)) g->end(world, kind, row);
        }
    }
    uint32_t put = 0;
    for (uint32_t i = 0; ok && i < count; i++) {
        told_wait *w = &items[i];
        if (w->flags & OVER) continue;
        const purr_entity owner = w->owner == UINT32_MAX ? (purr_entity){0} : owners[w->owner];
        const purr_columns *columns = g->tables->kinds[w->kind].columns;
        if (w->row == UINT32_MAX) w->row = purr_table_add(table_of(g, world, w->kind), columns);
        int32_t wake = now ? now - 1 : 0; // (One that looks at every tick did in the last)
        ok = g->get(world, w->kind, w->row, in, whole ? 0 : now, &wake) && wake >= 0;
        uint8_t *row = purr_table_cell(table_of(g, world, w->kind), columns, w->row, 0);
        *(purr_task *)(void *)row = (purr_task){.wake = wake, .owner = owner, .went = went,
                                                .scene = w->flags & SCENE_OWNERS ? g->scene(world, owner) : w->scene};
        memcpy(row + g->kinds[w->kind].born, &w->born, sizeof w->born);
        memcpy(row + g->kinds[w->kind].path, &w->path, sizeof w->path);
        if (w->flags & KEPT) g->keep(world, w->kind, w->row);
        sorted[put++] = w;
    }
    ok = ok && !in->failed;
    if (ok && put) place_told(g, world, recipient, sorted, put);
    // Where each is found is made again from the tables, at the next pass
    purr_waits_free((purr_waits *)(void *)((uint8_t *)world + g->tables->waits));
    free(items);
    free(sorted);
    free(names);
    free(owners);
    return ok;
}

// ---------------------------------------------------------------------------
// Handles

static uint32_t handle_slot(const purr_client_handles *l, const int64_t handle)
{
    uint32_t at = (uint32_t)(uint64_t)handle & (l->slot_count - 1u); // (The number is mixed already)
    while (l->slots[at] && l->items[l->slots[at] - 1u] != handle) at = (at + 1u) & (l->slot_count - 1u);
    return at;
}

bool purr_client_handles_has(const purr_client_handles *l, const int64_t handle)
{
    return l->count && l->slots[handle_slot(l, handle)];
}

void purr_client_handles_add(purr_client_handles *l, const int64_t handle)
{
    if (!handle || purr_client_handles_has(l, handle)) return;
    l->items = more(l->items, l->count, &l->room, sizeof *l->items);
    l->items[l->count++] = handle;
    if (l->count * 2u <= l->slot_count) {
        l->slots[handle_slot(l, handle)] = l->count;
        return;
    }
    l->slot_count = l->slot_count ? l->slot_count * 2u : 64u;
    free(l->slots);
    l->slots = purr_alloc_zeroed(l->slot_count, sizeof *l->slots);
    for (uint32_t i = 0; i < l->count; i++) l->slots[handle_slot(l, l->items[i])] = i + 1u;
}

void purr_client_handles_free(purr_client_handles *l)
{
    free(l->items);
    free(l->slots);
    *l = (purr_client_handles){0};
}

void purr_client_waits_note_over(const purr_client_wait_game *g, const purr_client_waits *l, purr_client_handles *handles)
{
    for (uint32_t i = 0; i < l->count; i++) {
        const purr_client_wait *w = &l->items[i];
        if (w->over && g->kinds[w->kind].handle) purr_client_handles_add(handles, purr_task_handle_of(w->born, w->path));
    }
}

void purr_client_waits_put_counts(purr_writer *out, const int64_t *counts, const uint32_t count)
{
    for (uint32_t from = 0; from < count; from += 8u) {
        uint8_t some = 0;
        for (uint32_t i = from; i < count && i < from + 8u; i++) some |= (uint8_t)((counts[i] != 0) << (i - from));
        purr_write_u8(out, some);
        for (uint32_t i = from; i < count && i < from + 8u; i++) if (counts[i]) purr_write_varint64(out, (uint64_t)counts[i]);
    }
}

bool purr_client_waits_get_counts(purr_reader *in, int64_t *counts, const uint32_t count)
{
    for (uint32_t from = 0; from < count; from += 8u) {
        const uint8_t some = purr_read_u8(in);
        if (count - from < 8u && some >> (count - from)) return false;
        for (uint32_t i = from; i < count && i < from + 8u; i++) {
            counts[i] = some >> (i - from) & 1u ? (int64_t)purr_read_varint64(in) : 0;
            if ((some >> (i - from) & 1u) && !counts[i]) return false;
        }
    }
    return !in->failed;
}
