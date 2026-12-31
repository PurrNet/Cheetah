#include "purr/tasks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint64_t purr_waits_made, purr_waits_sorted;

// What is kept beside each task's row, in a table with the same rows as the tasks': where the task waits, and where
// it is among its owner's tasks. A task is named by its kind and row, as one number.
typedef struct purr_task_beside {
    uint64_t next, prev;             // IN_BUCKET: in its tick's list
    uint64_t owner_next, owner_prev; // `linked`: among its owner's tasks, the newest first
    uint16_t list;                   // IN_NONE, IN_SOON or IN_BUCKET
    uint16_t linked;                 // Its owner's tasks have it: it is found from its owner
    int32_t at;                      // IN_BUCKET: the tick it waits for. IN_SOON, while `placed`: its place in `soon`
} purr_task_beside;

static const purr_task_beside UNKEPT = {UINT64_MAX, UINT64_MAX, UINT64_MAX, UINT64_MAX, 0, 0, 0};

enum {
    IN_NONE = 0,   // It waits for nothing: it ended, or a pass is ending it
    IN_SOON = 1,   // Among the ones the next pass looks at: in `soon`, found by when it started, or in `arrived`
    IN_BUCKET = 2, // In the list of the tick it waits for
};

#define NONE UINT64_MAX
#define PLACE_EACH 32u // A task looked for by when it started costs about what giving this many their places does
#define REF(kind, row) (((uint64_t)(kind) << 32) | (uint64_t)(row))
#define BESIDE_SHIFT 8u

static const uint32_t beside_sizes[] = {sizeof(purr_task_beside)};
static const purr_columns beside_columns = {1, BESIDE_SHIFT, beside_sizes};

// Tasks one after another, each saying the next and the one before in what is kept beside its row
typedef struct wait_list {
    uint64_t head, tail; // NONE when empty
    uint32_t count;
    uint32_t last;   // The order of the task added last
    uint32_t sorted; // Every task was added after one that started before it: they are in the order they started
    uint32_t purr_pad;
} wait_list;

static const wait_list EMPTY = {NONE, NONE, 0, 0, 1, 0};

// A tick tasks wait for, in the buckets' page: open-addressed by tick, a slot unused where `used` is 0
typedef struct wait_bucket {
    int32_t tick;
    uint32_t used;
    wait_list list;
} wait_bucket;

// An entity that has tasks, in the owners' pages: open-addressed by entity, a slot unused where the entity is null
typedef struct wait_owner {
    purr_entity owner;
    uint64_t head;
} wait_owner;

#define OWNER_SHIFT 7u
#define OWNER_SLOTS (1u << OWNER_SHIFT)
#define OWNER_BYTES (OWNER_SLOTS * (uint32_t)sizeof(wait_owner))

// What a pass hands out besides `soon`, and what it works in: this thread's, kept from pass to pass, so a pass
// allocates nothing once they have grown to what its world needs. A world's passes are one at a time, and a pass
// runs no other.
static PURR_THREAD_LOCAL struct {
    purr_task_at *ending, *ended, *owned;
    uint32_t ending_room, ended_room, owned_room, ended_count;
    purr_wait_due *run;
    uint32_t run_room;
    uint32_t *holes; // The places in `soon` of the tasks that left it during the pass
    uint32_t holes_room, holes_count;
    purr_task_at *by_kind; // The ended tasks, as they are put by kind
    uint32_t by_kind_room;
    uint32_t *spans;
    uint32_t spans_room;
    uint32_t *signs; // The signs of the entities that went before a pass
    uint32_t signs_room;
} scratch;

static void *room_for(void *items, uint32_t *room, const uint32_t count, const size_t size)
{
    if (count <= *room) return items;
    uint32_t grown = *room ? *room * 2u : 64u;
    while (grown < count) {
        if (grown > UINT32_MAX / 2u) purr_out_of_memory();
        grown *= 2u;
    }
    items = purr_realloc(items, (size_t)*room * size, (size_t)grown * size);
    *room = grown;
    return items;
}

static inline purr_waits *waits_of(void *world, const purr_task_tables *t)
{
    return (purr_waits *)(void *)((uint8_t *)world + t->waits);
}

static inline purr_entities *entities_of(void *world, const purr_task_tables *t)
{
    return (purr_entities *)(void *)((uint8_t *)world + t->entities);
}

static inline purr_table *table_of(void *world, const purr_task_tables *t, const uint32_t kind)
{
    return (purr_table *)(void *)((uint8_t *)world + t->kinds[kind].table);
}

static inline const purr_task *task_at(const void *world, const purr_task_tables *t, const uint64_t ref)
{
    const purr_task_kind *k = &t->kinds[ref >> 32];
    return purr_table_get((const purr_table *)(const void *)((const uint8_t *)world + k->table), k->columns, (uint32_t)ref, 0);
}

static inline const purr_task_beside *beside_get(const purr_waits *x, const uint64_t ref)
{
    return purr_table_get(&x->beside[ref >> 32], &beside_columns, (uint32_t)ref, 0);
}

// To change: its page is made this world's own, and stays where it is until a snapshot shares it again
static inline purr_task_beside *beside_mut(purr_waits *x, const uint64_t ref)
{
    const uint32_t row = (uint32_t)ref;
    return (purr_task_beside *)purr_table_column_mut(&x->beside[ref >> 32], &beside_columns, row >> BESIDE_SHIFT, 0)
         + (row & ((1u << BESIDE_SHIFT) - 1u));
}

static _Noreturn void fault(const char *what, const uint32_t kind, const uint32_t row, const int32_t now)
{
    fprintf(stderr,
            "purr: the match's waiting tasks are inconsistent (%s: task table %u, row %u, tick %d). This is a bug in "
            "Purr, not in your game. Report it with this line.\n",
            what, kind, row, now);
    abort();
}

// ---------------------------------------------------------------------------
// The ticks tasks wait for

static inline uint32_t bucket_home(const purr_waits *x, const int32_t tick)
{
    return ((uint32_t)tick * 2654435761u) & (x->bucket_room - 1u);
}

static const wait_bucket *bucket_find(const purr_waits *x, const int32_t tick)
{
    if (!x->bucket_count) return NULL;
    const wait_bucket *all = purr_page_data(x->buckets);
    for (uint32_t i = bucket_home(x, tick);; i = (i + 1u) & (x->bucket_room - 1u)) {
        if (!all[i].used) return NULL;
        if (all[i].tick == tick) return &all[i];
    }
}

// The buckets to write: the page is this world's own after it
static wait_bucket *buckets_mut(purr_waits *x)
{
    x->buckets = purr_page_own(x->buckets, 1, x->bucket_room * (uint32_t)sizeof(wait_bucket));
    return purr_page_data(x->buckets);
}

// The tick's bucket, made if there is none, to write
static wait_bucket *bucket_make(purr_waits *x, const int32_t tick)
{
    if ((x->bucket_count + 1u) * 2u > x->bucket_room) { // Half full at most
        const uint32_t room = x->bucket_room ? x->bucket_room * 2u : 16u;
        if (room > UINT32_MAX / sizeof(wait_bucket)) purr_out_of_memory();
        purr_page *grown = purr_page_new(room * (uint32_t)sizeof(wait_bucket));
        wait_bucket *to = purr_page_data(grown);
        const wait_bucket *from = x->buckets ? purr_page_data(x->buckets) : NULL;
        const uint32_t had = x->bucket_room;
        x->bucket_room = room;
        for (uint32_t i = 0; i < had; i++) {
            if (!from[i].used) continue;
            uint32_t at = bucket_home(x, from[i].tick);
            while (to[at].used) at = (at + 1u) & (room - 1u);
            to[at] = from[i];
        }
        if (x->buckets) purr_page_release(x->buckets, 1);
        x->buckets = grown;
    }
    wait_bucket *all = buckets_mut(x);
    for (uint32_t i = bucket_home(x, tick);; i = (i + 1u) & (x->bucket_room - 1u)) {
        if (all[i].used && all[i].tick != tick) continue;
        if (!all[i].used) {
            all[i] = (wait_bucket){tick, 1u, EMPTY};
            x->bucket_count++;
        }
        return &all[i];
    }
}

// Takes a bucket out: the ones after it that it stood before move up, so every bucket is still found from its home
static void bucket_drop(purr_waits *x, const int32_t tick)
{
    wait_bucket *all = buckets_mut(x);
    const uint32_t mask = x->bucket_room - 1u;
    uint32_t i = bucket_home(x, tick);
    while (all[i].used && all[i].tick != tick) i = (i + 1u) & mask;
    if (!all[i].used) return;
    for (uint32_t j = i;;) {
        j = (j + 1u) & mask;
        if (!all[j].used) break;
        const uint32_t home = bucket_home(x, all[j].tick);
        if (((j - home) & mask) >= ((j - i) & mask)) { // Its home is at or before the gap: it fills it
            all[i] = all[j];
            i = j;
        }
    }
    memset(&all[i], 0, sizeof all[i]);
    x->bucket_count--;
}

// A task joins its tick's list, at the end
static void bucket_add(purr_waits *x, const uint64_t ref, const uint32_t order, const int32_t tick)
{
    wait_list *l = &bucket_make(x, tick)->list;
    purr_task_beside *b = beside_mut(x, ref);
    b->next = NONE;
    b->prev = l->tail;
    b->list = IN_BUCKET;
    b->at = tick;
    if (l->tail != NONE) beside_mut(x, l->tail)->next = ref;
    else l->head = ref;
    l->tail = ref;
    if (l->count && order < l->last) l->sorted = 0; // One that started before the last: not the order they started in
    l->last = order;
    l->count++;
}

// A task in a tick's list leaves it
static void bucket_remove(purr_waits *x, const uint64_t ref)
{
    purr_task_beside *b = beside_mut(x, ref);
    const int32_t tick = b->at;
    const uint64_t prev = b->prev, next = b->next;
    b->list = IN_NONE;
    b->prev = b->next = NONE;
    if (prev != NONE) beside_mut(x, prev)->next = next;
    if (next != NONE) beside_mut(x, next)->prev = prev;
    wait_bucket *all = buckets_mut(x);
    wait_list *l = &(all + (bucket_find(x, tick) - all))->list;
    if (prev == NONE) l->head = next;
    if (next == NONE) l->tail = prev;
    if (!--l->count) bucket_drop(x, tick);
}

// ---------------------------------------------------------------------------
// The entities that have tasks

static inline uint64_t owner_hash(const purr_entity e)
{
    uint64_t h = e.lineage ^ (e.birth * UINT64_C(0x9E3779B97F4A7C15));
    h ^= h >> 32;
    h *= UINT64_C(0xD6E8FEB86659FD93);
    return h ^ (h >> 32);
}

static inline uint32_t owner_home(const purr_waits *x, const purr_entity e)
{
    return (uint32_t)owner_hash(e) & (x->owner_room - 1u);
}

// An owner's sign, which a task its owner's tasks have not got carries where it is looked at: never 0, which says
// there is nothing to ask
static inline uint32_t owner_sign(const purr_entity e)
{
    return (uint32_t)(owner_hash(e) >> 32) | 1u;
}

static inline const wait_owner *owner_get(const purr_waits *x, const uint32_t i)
{
    return (const wait_owner *)purr_page_data(x->owners[i >> OWNER_SHIFT]) + (i & (OWNER_SLOTS - 1u));
}

static inline wait_owner *owner_mut(purr_waits *x, const uint32_t i)
{
    purr_page **p = &x->owners[i >> OWNER_SHIFT];
    *p = purr_page_own(*p, 1, OWNER_BYTES);
    return (wait_owner *)purr_page_data(*p) + (i & (OWNER_SLOTS - 1u));
}

#define OWNER_ABSENT UINT32_MAX

static uint32_t owner_find(const purr_waits *x, const purr_entity e)
{
    if (!x->owner_count) return OWNER_ABSENT;
    for (uint32_t i = owner_home(x, e);; i = (i + 1u) & (x->owner_room - 1u)) {
        const wait_owner *o = owner_get(x, i);
        if (purr_entity_is_null(o->owner)) return OWNER_ABSENT;
        if (purr_entity_equal(o->owner, e)) return i;
    }
}

// An entity that isn't among them, with its first task
static void owner_add(purr_waits *x, const purr_entity e, const uint64_t head)
{
    if ((x->owner_count + 1u) * 2u > x->owner_room) { // Half full at most
        const uint32_t pages = x->owner_pages ? x->owner_pages * 2u : 1u;
        if (pages > (UINT32_MAX >> OWNER_SHIFT)) purr_out_of_memory();
        purr_page **had = x->owners;
        const uint32_t had_pages = x->owner_pages, had_room = x->owner_room;
        x->owners = purr_alloc((size_t)pages * sizeof *x->owners);
        for (uint32_t p = 0; p < pages; p++) x->owners[p] = purr_page_new(OWNER_BYTES);
        x->owner_pages = pages;
        x->owner_room = pages << OWNER_SHIFT;
        for (uint32_t i = 0; i < had_room; i++) {
            const wait_owner *o = (const wait_owner *)purr_page_data(had[i >> OWNER_SHIFT]) + (i & (OWNER_SLOTS - 1u));
            if (purr_entity_is_null(o->owner)) continue;
            uint32_t at = owner_home(x, o->owner);
            while (!purr_entity_is_null(owner_get(x, at)->owner)) at = (at + 1u) & (x->owner_room - 1u);
            // (The new pages are this world's alone: written where they are)
            *((wait_owner *)purr_page_data(x->owners[at >> OWNER_SHIFT]) + (at & (OWNER_SLOTS - 1u))) = *o;
        }
        for (uint32_t p = 0; p < had_pages; p++) purr_page_release(had[p], 1);
        free(had);
    }
    uint32_t at = owner_home(x, e);
    while (!purr_entity_is_null(owner_get(x, at)->owner)) at = (at + 1u) & (x->owner_room - 1u);
    *owner_mut(x, at) = (wait_owner){e, head};
    x->owner_count++;
}

static void owner_remove(purr_waits *x, uint32_t i)
{
    const uint32_t mask = x->owner_room - 1u;
    for (uint32_t j = i;;) {
        j = (j + 1u) & mask;
        const wait_owner o = *owner_get(x, j);
        if (purr_entity_is_null(o.owner)) break;
        const uint32_t home = owner_home(x, o.owner);
        if (((j - home) & mask) >= ((j - i) & mask)) {
            *owner_mut(x, i) = o;
            i = j;
        }
    }
    memset(owner_mut(x, i), 0, sizeof(wait_owner));
    x->owner_count--;
}

// A task joins its owner's, as the newest. An owner that had none is asked whether it is alive, unless the caller
// knows (`alive`): one that isn't is noted, as the entity table would have, for the next pass to end its tasks.
static void owner_link(purr_waits *x, purr_entities *entities, const uint64_t ref, const purr_entity owner, const bool alive)
{
    const uint32_t i = owner_find(x, owner);
    purr_task_beside *b = beside_mut(x, ref);
    b->owner_prev = NONE;
    b->linked = 1u;
    if (i == OWNER_ABSENT) {
        b->owner_next = NONE;
        owner_add(x, owner, ref);
        if (!alive && !purr_entity_alive(entities, owner)) purr_entities_gone_note(entities, owner);
        return;
    }
    wait_owner *o = owner_mut(x, i);
    b->owner_next = o->head;
    beside_mut(x, o->head)->owner_prev = ref;
    o->head = ref;
}

// (Only as it ends: `linked` stays as it was, and goes with its row)
static void owner_unlink(purr_waits *x, const uint64_t ref, const purr_entity owner)
{
    purr_task_beside *b = beside_mut(x, ref);
    const uint64_t prev = b->owner_prev, next = b->owner_next;
    b->owner_prev = b->owner_next = NONE;
    if (next != NONE) beside_mut(x, next)->owner_prev = prev;
    if (prev != NONE) {
        beside_mut(x, prev)->owner_next = next;
        return;
    }
    const uint32_t i = owner_find(x, owner);
    if (i == OWNER_ABSENT || owner_get(x, i)->head != ref) return;
    if (next == NONE) owner_remove(x, i);
    else owner_mut(x, i)->head = next;
}

// ---------------------------------------------------------------------------
// The tasks the next pass looks at

static int due_compare(const void *a, const void *b)
{
    const uint32_t x = ((const purr_wait_due *)a)->order, y = ((const purr_wait_due *)b)->order;
    return x < y ? -1 : x > y ? 1 : 0;
}

// Tasks put in the order they started. Tasks that came in that order are in it already, which is all a tick of
// tasks that go on one after another costs: the caller asks only for the ones that didn't. Those are: what a world
// that came as bytes has in its tables, whose rows are wherever the rows taken out before left them; a tick's list
// that got waits of different lengths, the later sleeper having started first; and a task an answer woke, which
// joins the ones to look at behind tasks that started after it.
static void due_sort(purr_wait_due *run, const uint32_t n)
{
    qsort(run, n, sizeof *run, due_compare);
    __atomic_add_fetch(&purr_waits_sorted, 1u, __ATOMIC_RELAXED);
}

static inline const purr_wait_due *soon_get(const purr_waits *x)
{
    return x->soon ? purr_page_data(x->soon) : NULL;
}

// `soon` to write, with room for `count` tasks: this world's own page after it
static purr_wait_due *soon_mut(purr_waits *x, const uint32_t count)
{
    if (count > x->soon_room) {
        uint32_t room = x->soon_room ? x->soon_room : 32u;
        while (room < count) {
            if (room > UINT32_MAX / (2u * sizeof(purr_wait_due))) purr_out_of_memory();
            room *= 2u;
        }
        purr_page *grown = purr_page_new(room * (uint32_t)sizeof(purr_wait_due));
        if (x->soon_count) memcpy(purr_page_data(grown), purr_page_data(x->soon), (size_t)x->soon_count * sizeof(purr_wait_due));
        if (x->soon) purr_page_release(x->soon, 1);
        x->soon = grown;
        x->soon_room = room;
    } else {
        x->soon = purr_page_own(x->soon, 1, x->soon_count * (uint32_t)sizeof(purr_wait_due));
    }
    return purr_page_data(x->soon);
}

// Where in `soon` the task that started at `order` is, or PURR_WAIT_NONE: they are in that order, each its own
static uint32_t soon_find(const purr_waits *x, const uint32_t order)
{
    const purr_wait_due *s = soon_get(x);
    uint32_t low = 0, high = x->soon_count;
    while (low < high) {
        const uint32_t mid = low + (high - low) / 2u;
        if (s[mid].order < order) low = mid + 1u;
        else high = mid;
    }
    return low < x->soon_count && s[low].order == order ? low : PURR_WAIT_NONE;
}

// Tasks in the order they started join `soon`, each where that order puts it. Ones started after every task
// there, which is what tasks started since hold, go at the end and move nothing.
static void soon_merge(purr_waits *x, const purr_wait_due *run, const uint32_t n)
{
    if (!n) return;
    if (n > UINT32_MAX - x->soon_count) purr_out_of_memory();
    purr_wait_due *s = soon_mut(x, x->soon_count + n);
    uint32_t i = x->soon_count, j = n, k = i + n;
    while (j) {
        if (i && s[i - 1u].order > run[j - 1u].order) s[--k] = s[--i];
        else s[--k] = run[--j];
    }
    x->soon_count += n;
}

// The ones that joined since `soon` was last put in order join it
static void soon_take_arrived(purr_waits *x)
{
    if (!x->arrived_count) return;
    if (!x->arrived_sorted) due_sort(x->arrived, x->arrived_count);
    soon_merge(x, x->arrived, x->arrived_count);
    x->arrived_count = 0;
    x->arrived_sorted = 1u;
}

// The tasks the pass noted as having left `soon` (scratch.holes) are taken out of it, the rest closing up
static void soon_close(purr_waits *x)
{
    if (!scratch.holes_count) return;
    purr_wait_due *s = soon_mut(x, x->soon_count);
    uint32_t first = x->soon_count;
    for (uint32_t i = 0; i < scratch.holes_count; i++) {
        const uint32_t at = scratch.holes[i];
        s[at].kind = UINT32_MAX;
        if (at < first) first = at;
    }
    uint32_t kept = first;
    for (uint32_t i = first; i < x->soon_count; i++) {
        if (s[i].kind != UINT32_MAX) s[kept++] = s[i];
    }
    x->soon_count = kept;
    scratch.holes_count = 0;
}

// Each task in `soon` gets its place there beside its row: good for the rows this pass's end takes out, which is
// all that happens before `soon` next changes
static void soon_place(purr_waits *x)
{
    const purr_wait_due *s = soon_get(x);
    for (uint32_t i = 0; i < x->soon_count; i++) beside_mut(x, REF(s[i].kind, s[i].row))->at = (int32_t)i;
    x->placed = 1u;
}

static void hole_add(const uint32_t at)
{
    scratch.holes = room_for(scratch.holes, &scratch.holes_room, scratch.holes_count + 1u, sizeof *scratch.holes);
    scratch.holes[scratch.holes_count++] = at;
}

// A task joins the ones the next pass looks at, with its owner's sign if its owner's tasks have not got it
static void arrived_add(purr_waits *x, const uint64_t ref, const uint32_t order, const uint32_t sign)
{
    x->arrived = room_for(x->arrived, &x->arrived_room, x->arrived_count + 1u, sizeof *x->arrived);
    if (x->arrived_count && order < x->arrived_last) x->arrived_sorted = 0;
    x->arrived_last = order;
    x->arrived[x->arrived_count++] = (purr_wait_due){(uint32_t)(ref >> 32), (uint32_t)ref, order, sign};
    beside_mut(x, ref)->list = IN_SOON;
}

// A task that is among the ones the next pass looks at leaves them. During a pass `soon` stays as the pass was
// given it, and the task's place is noted for the pass's end; `at` is its place if the caller knows it.
static void soon_leave(purr_waits *x, const uint64_t ref, const uint32_t order, uint32_t at)
{
    const purr_wait_due *s = soon_get(x);
    if (at >= x->soon_count || s[at].order != order) at = soon_find(x, order);
    if (at != PURR_WAIT_NONE) {
        if (x->passing) {
            hole_add(at);
            return;
        }
        purr_wait_due *own = soon_mut(x, x->soon_count);
        memmove(own + at, own + at + 1u, (size_t)(x->soon_count - at - 1u) * sizeof *own);
        x->soon_count--;
        return;
    }
    for (uint32_t i = 0; i < x->arrived_count; i++) { // It joined since: few do between two passes
        if (REF(x->arrived[i].kind, x->arrived[i].row) != ref) continue;
        memmove(x->arrived + i, x->arrived + i + 1u, (size_t)(x->arrived_count - i - 1u) * sizeof *x->arrived);
        x->arrived_count--;
        return;
    }
    for (uint32_t i = 0; i < x->far_loose_count; i++) {
        if (REF(x->far_loose[i].kind, x->far_loose[i].row) != ref) continue;
        x->far_loose[i] = x->far_loose[--x->far_loose_count];
        return;
    }
}

// A task waits for `wake` (0 or more): with the ones the next pass looks at, or in that tick's list. One that
// goes into a tick's list is found from its owner from then on, without being looked at: its owner's tasks get it
// if they had not (`alive`: the caller knows the owner is alive).
static void wait_put(purr_waits *x, purr_entities *entities, const uint64_t ref, const uint32_t order, const int32_t wake,
                     const purr_entity owner, const bool alive)
{
    const bool loose = !purr_entity_is_null(owner) && !beside_get(x, ref)->linked;
    if ((uint32_t)wake <= x->near) {
        arrived_add(x, ref, order, loose ? owner_sign(owner) : 0u);
        return;
    }
    if (loose) {
        owner_link(x, entities, ref, owner, alive);
        x->loose--;
    }
    bucket_add(x, ref, order, wake);
}

// A task that ends is none of its owner's any more
static void owner_drop(purr_waits *x, const uint64_t ref, const purr_entity owner)
{
    if (purr_entity_is_null(owner)) return;
    if (beside_get(x, ref)->linked) owner_unlink(x, ref, owner);
    else x->loose--;
}

// Out of wherever it waits
static void wait_out(purr_waits *x, const uint64_t ref, const uint32_t order, const uint32_t at)
{
    const uint32_t list = beside_get(x, ref)->list;
    if (list == IN_BUCKET) bucket_remove(x, ref);
    else if (list == IN_SOON) {
        soon_leave(x, ref, order, at);
        beside_mut(x, ref)->list = IN_NONE;
    }
}

// A tick's list joins the ones to look at: its tasks in the order they started, each where that puts it
static void bucket_take(purr_waits *x, const void *world, const purr_task_tables *t, const int32_t tick)
{
    const wait_bucket *k = bucket_find(x, tick);
    if (!k) return;
    const wait_list l = k->list;
    bucket_drop(x, tick);
    purr_wait_due *run = scratch.run = room_for(scratch.run, &scratch.run_room, l.count, sizeof *run);
    uint32_t n = 0;
    for (uint64_t ref = l.head; ref != NONE;) {
        purr_task_beside *b = beside_mut(x, ref);
        run[n++] = (purr_wait_due){(uint32_t)(ref >> 32), (uint32_t)ref, task_at(world, t, ref)->order, 0};
        const uint64_t next = b->next;
        b->list = IN_SOON;
        b->next = b->prev = NONE;
        ref = next;
    }
    if (!l.sorted) due_sort(run, n);
    soon_merge(x, run, n);
}

// ---------------------------------------------------------------------------

static void stopped_add(purr_waits *x, const uint32_t kind, const uint32_t row)
{
    x->stopped = room_for(x->stopped, &x->stopped_room, x->stopped_count + 1u, sizeof *x->stopped);
    x->stopped[x->stopped_count++] = (purr_task_at){kind, row};
}

static void left_add(purr_waits *x, const uint32_t kind, const uint32_t row)
{
    x->left = room_for(x->left, &x->left_room, x->left_count + 1u, sizeof *x->left);
    x->left[x->left_count++] = (purr_task_at){kind, row};
}

void purr_waits_free(purr_waits *x)
{
    for (uint32_t k = 0; k < x->kinds; k++) purr_table_free(&x->beside[k], &beside_columns);
    free(x->beside);
    if (x->soon) purr_page_release(x->soon, 1);
    free(x->arrived);
    if (x->buckets) purr_page_release(x->buckets, 1);
    for (uint32_t p = 0; p < x->owner_pages; p++) purr_page_release(x->owners[p], 1);
    free(x->owners);
    free(x->stopped);
    free(x->left);
    free(x->far_loose);
    memset(x, 0, sizeof *x);
}

void purr_waits_copy(purr_waits *to, const purr_waits *from)
{
    if (to == from) return;
    if (!from->built) {
        purr_waits_free(to);
        return;
    }
    if (to->kinds != from->kinds) {
        for (uint32_t k = 0; k < to->kinds; k++) purr_table_free(&to->beside[k], &beside_columns);
        free(to->beside);
        to->beside = purr_alloc_zeroed(from->kinds ? from->kinds : 1u, sizeof *to->beside);
        to->kinds = from->kinds;
    }
    for (uint32_t k = 0; k < from->kinds; k++) purr_table_copy(&to->beside[k], &from->beside[k], &beside_columns);
    // Its pages first, then letting go of to's: they can be the same ones
    if (from->soon) purr_page_retain(from->soon);
    if (from->buckets) purr_page_retain(from->buckets);
    for (uint32_t p = 0; p < from->owner_pages; p++) purr_page_retain(from->owners[p]);
    if (to->soon) purr_page_release(to->soon, 1);
    if (to->buckets) purr_page_release(to->buckets, 1);
    for (uint32_t p = 0; p < to->owner_pages; p++) purr_page_release(to->owners[p], 1);
    to->soon = from->soon;
    to->soon_count = from->soon_count;
    to->soon_room = from->soon_room;
    to->buckets = from->buckets;
    to->bucket_count = from->bucket_count;
    to->bucket_room = from->bucket_room;
    if (to->owner_pages != from->owner_pages) {
        free(to->owners);
        to->owners = from->owner_pages ? purr_alloc((size_t)from->owner_pages * sizeof *to->owners) : NULL;
        to->owner_pages = from->owner_pages;
    }
    if (from->owner_pages) memcpy(to->owners, from->owners, (size_t)from->owner_pages * sizeof *to->owners);
    to->owner_count = from->owner_count;
    to->owner_room = from->owner_room;
    to->arrived = room_for(to->arrived, &to->arrived_room, from->arrived_count, sizeof *to->arrived);
    if (from->arrived_count) memcpy(to->arrived, from->arrived, (size_t)from->arrived_count * sizeof *to->arrived);
    to->arrived_count = from->arrived_count;
    to->arrived_last = from->arrived_last;
    to->arrived_sorted = from->arrived_sorted;
    to->stopped = room_for(to->stopped, &to->stopped_room, from->stopped_count, sizeof *to->stopped);
    if (from->stopped_count) memcpy(to->stopped, from->stopped, (size_t)from->stopped_count * sizeof *to->stopped);
    to->stopped_count = from->stopped_count;
    to->left = room_for(to->left, &to->left_room, from->left_count, sizeof *to->left);
    if (from->left_count) memcpy(to->left, from->left, (size_t)from->left_count * sizeof *to->left);
    to->left_count = from->left_count;
    to->far_loose = room_for(to->far_loose, &to->far_loose_room, from->far_loose_count, sizeof *to->far_loose);
    if (from->far_loose_count) memcpy(to->far_loose, from->far_loose, (size_t)from->far_loose_count * sizeof *to->far_loose);
    to->far_loose_count = from->far_loose_count;
    to->built = from->built;
    to->passed = from->passed;
    to->near = from->near;
    to->loose = from->loose;
    to->eager = from->eager;
    to->far_skipped = from->far_skipped;
    to->passing = 0;
}

static void set_passed(purr_waits *x, const int64_t passed)
{
    x->passed = passed < INT32_MIN ? INT32_MIN : (int32_t)passed;
    x->near = passed < -1 ? 0u : passed >= INT32_MAX - 1 ? (uint32_t)INT32_MAX : (uint32_t)(passed + 2);
}

// Everything made from the tables, as a world whose last pass was at `passed` has it: one look at every row.
static void waits_make(void *world, const purr_task_tables *t, const int64_t passed)
{
    purr_waits *x = waits_of(world, t);
    purr_entities *entities = entities_of(world, t);
    purr_waits_free(x);
    x->built = 1u;
    x->kinds = t->count;
    x->beside = purr_alloc_zeroed(t->count ? t->count : 1u, sizeof *x->beside);
    x->arrived_sorted = 1u;
    set_passed(x, passed);
    purr_entities_watch_gone(entities);
    uint32_t n = 0, last = 0;
    bool ordered = true;
    for (uint32_t kind = 0; kind < t->count; kind++) {
        if (!t->kinds[kind].columns) continue;
        const uint32_t rows = table_of(world, t, kind)->count;
        for (uint32_t row = 0; row < rows; row++) {
            const uint64_t ref = REF(kind, row);
            const purr_task task = *task_at(world, t, ref);
            purr_table_add(&x->beside[kind], &beside_columns);
            *beside_mut(x, ref) = UNKEPT;
            if (task.wake < 0) { // Ended, and its row not taken out yet: the pass's end does
                left_add(x, kind, row);
                continue;
            }
            const bool owned = !purr_entity_is_null(task.owner);
            if (t->cancelled && t->cancelled(world, kind, row)) stopped_add(x, kind, row);
            if ((uint32_t)task.wake > x->near) {
                // (An owner that is gone is noted where it joins: the pass ends its tasks, as it does those of the
                // entities the table says went)
                if (owned) owner_link(x, entities, ref, task.owner, false);
                bucket_add(x, ref, task.order, task.wake);
                continue;
            }
            uint32_t sign = 0;
            if (owned) { // Among the ones to look at, where a pass finds it by its owner's sign
                x->loose++;
                if (!purr_entity_alive(entities, task.owner)) purr_entities_gone_note(entities, task.owner);
                sign = owner_sign(task.owner);
            }
            scratch.run = room_for(scratch.run, &scratch.run_room, n + 1u, sizeof *scratch.run);
            if (n && task.order < last) ordered = false;
            last = task.order;
            scratch.run[n++] = (purr_wait_due){kind, row, task.order, sign};
            beside_mut(x, ref)->list = IN_SOON;
        }
    }
    if (!ordered) due_sort(scratch.run, n);
    soon_merge(x, scratch.run, n);
    __atomic_add_fetch(&purr_waits_made, 1u, __ATOMIC_RELAXED);
}

void purr_waits_started(void *world, const purr_task_tables *t, const uint32_t kind, const uint32_t row, const uint32_t order,
                        const int32_t wake, const purr_entity owner, const bool owner_alive)
{
    purr_waits *x = waits_of(world, t);
    if (!x->built) return; // The next pass makes it, this task with the rest
    if (x->beside[kind].count != row) fault("a task started in a table something else wrote", kind, row, x->passed);
    const uint64_t ref = REF(kind, row);
    purr_entities *entities = entities_of(world, t);
    purr_table_add(&x->beside[kind], &beside_columns);
    *beside_mut(x, ref) = UNKEPT;
    if (!purr_entity_is_null(owner)) {
        if (x->eager) owner_link(x, entities, ref, owner, owner_alive);
        else {
            // Its owner's tasks get it when it first waits in a tick's list. Until then a pass finds it, if its
            // owner goes, among the ones to look at: an owner that is gone already is noted as one that went
            x->loose++;
            if ((uint32_t)wake <= x->near && !owner_alive && !purr_entity_alive(entities, owner)) purr_entities_gone_note(entities, owner);
        }
    }
    wait_put(x, entities, ref, order, wake, owner, owner_alive);
}

void purr_waits_woke(void *world, const purr_task_tables *t, const uint32_t kind, const uint32_t row)
{
    purr_waits *x = waits_of(world, t);
    if (!x->built) return;
    const uint64_t ref = REF(kind, row);
    if (row >= x->beside[kind].count || beside_get(x, ref)->list != IN_BUCKET) return; // (Looked at next pass anyway)
    const purr_task *task = task_at(world, t, ref);
    if (task->wake < 0) return;
    bucket_remove(x, ref);
    wait_put(x, entities_of(world, t), ref, task->order, task->wake, task->owner, false);
}

void purr_waits_stop(void *world, const purr_task_tables *t, const uint32_t kind, const uint32_t row)
{
    purr_waits *x = waits_of(world, t);
    if (!x->built) return; // Made from the tables at the next pass, which asks of each task whether it was cancelled
    stopped_add(x, kind, row);
}

static int at_compare(const void *a, const void *b)
{
    const purr_task_at *x = a, *y = b;
    if (x->kind != y->kind) return x->kind < y->kind ? -1 : 1;
    return x->row < y->row ? -1 : x->row > y->row ? 1 : 0;
}

// By kind, and each kind's from its last row down
static int leaving_compare(const void *a, const void *b)
{
    const purr_task_at *x = a, *y = b;
    if (x->kind != y->kind) return x->kind < y->kind ? -1 : 1;
    return x->row > y->row ? -1 : x->row < y->row ? 1 : 0;
}

static uint32_t chain_take(const purr_waits *x, const uint64_t head, uint32_t n)
{
    for (uint64_t ref = head; ref != NONE; ref = beside_get(x, ref)->owner_next) {
        scratch.ending = room_for(scratch.ending, &scratch.ending_room, n + 1u, sizeof *scratch.ending);
        scratch.ending[n++] = (purr_task_at){(uint32_t)(ref >> 32), (uint32_t)ref};
    }
    return n;
}

// The tasks to end that are none of their owner's tasks yet: each is among the ones to look at, with its owner's
// sign, and the ones whose owner went are found by going through those, which a pass before which no entity went
// never does. A look at each sign, and at a task's row only where its sign is one that went: its owner is asked
// then, as an entity with the same sign may be alive, and one that went may be back. `lost`: nothing says which
// went, and each of their owners is asked.
static uint32_t loose_take(const purr_waits *x, const void *world, const purr_task_tables *t, const purr_entities *entities,
                           const purr_entity *gone, const uint32_t count, const bool lost, uint32_t n)
{
    const purr_wait_due *s = soon_get(x);
    uint32_t mask = 0;
    uint64_t any = 0; // A bit for each sign that went: most tasks' are none of them, and are asked no more
    if (!lost) { // The signs that went, open-addressed: none is 0
        uint32_t room = 16u;
        while (room / 2u < count) room *= 2u;
        scratch.signs = room_for(scratch.signs, &scratch.signs_room, room, sizeof *scratch.signs);
        memset(scratch.signs, 0, (size_t)room * sizeof *scratch.signs);
        mask = room - 1u;
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t sign = owner_sign(gone[i]);
            any |= UINT64_C(1) << (sign >> 26);
            uint32_t at = (sign >> 1) & mask;
            while (scratch.signs[at] && scratch.signs[at] != sign) at = (at + 1u) & mask;
            scratch.signs[at] = sign;
        }
    }
    for (uint32_t which = 0; which < 2u; which++) {
        const purr_wait_due *list = which ? x->far_loose : s;
        const uint32_t total = which ? x->far_loose_count : x->soon_count;
        for (uint32_t i = 0; i < total; i++) {
            const uint32_t sign = list[i].owner;
            if (!sign) continue;
            if (!lost) {
                if (!((any >> (sign >> 26)) & 1u)) continue;
                uint32_t at = (sign >> 1) & mask;
                while (scratch.signs[at] && scratch.signs[at] != sign) at = (at + 1u) & mask;
                if (!scratch.signs[at]) continue;
            }
            const purr_task *task = task_at(world, t, REF(list[i].kind, list[i].row));
            if (task->wake < 0 || purr_entity_is_null(task->owner) || purr_entity_alive(entities, task->owner)) continue;
            scratch.ending = room_for(scratch.ending, &scratch.ending_room, n + 1u, sizeof *scratch.ending);
            scratch.ending[n++] = (purr_task_at){list[i].kind, list[i].row};
        }
    }
    return n;
}

// Every task joins its owner's, and each that starts from here on does as it starts: something counts or ends an
// entity's tasks, which finds them from the entity. The ones that had not joined are all among the tasks to look
// at.
static void eager_make(purr_waits *x, void *world, const purr_task_tables *t)
{
    purr_entities *entities = entities_of(world, t);
    x->eager = 1u;
    for (uint32_t which = 0; which < 3u && x->loose; which++) {
        const purr_wait_due *list = which == 0 ? soon_get(x) : which == 1 ? x->arrived : x->far_loose;
        const uint32_t count = which == 0 ? x->soon_count : which == 1 ? x->arrived_count : x->far_loose_count;
        for (uint32_t i = 0; i < count && x->loose; i++) {
            if (!list[i].owner) continue;
            const uint64_t ref = REF(list[i].kind, list[i].row);
            const purr_task_beside *b = beside_get(x, ref);
            if (b->linked || b->list != IN_SOON) continue; // (One that left during this pass: its place stays until the pass ends)
            owner_link(x, entities, ref, task_at(world, t, ref)->owner, false);
            x->loose--;
        }
    }
    x->far_loose_count = 0;
}

static bool checking(void)
{
#ifdef PURR_REPLAY_REACTOR
    return false; // The private verifier has no host environment.
#else
    static int state; // 0: not asked yet. 1: checking. 2: not
    int now = __atomic_load_n(&state, __ATOMIC_RELAXED);
    if (!now) {
        const char *value = getenv("PURR_TASKS_CHECK");
        now = value && *value && strcmp(value, "0") != 0 ? 1 : 2;
        __atomic_store_n(&state, now, __ATOMIC_RELAXED);
    }
    return now == 1;
#endif
}

bool purr_tasks_checking(void)
{
    return checking();
}

// What a pass that went through every row would end and go on with, against what this one was given
static void waits_check(void *world, const purr_task_tables *t, const int32_t now, const purr_task_at *ending,
                        const uint32_t ending_count, const purr_wait_due *due, const uint32_t due_count)
{
    const purr_entities *entities = entities_of(world, t);
    const purr_waits *x = waits_of(world, t);
    purr_wait_due *expected = NULL;
    uint32_t count = 0, room = 0, e = 0, loose = 0;
    for (uint32_t kind = 0; kind < t->count; kind++) {
        if (!t->kinds[kind].columns) continue;
        const uint32_t rows = table_of(world, t, kind)->count;
        for (uint32_t row = 0; row < rows; row++) {
            const purr_task *task = task_at(world, t, REF(kind, row));
            if (task->wake < 0) continue;
            const bool gone = (!purr_entity_is_null(task->owner) && !purr_entity_alive(entities, task->owner))
                           || (t->cancelled && t->cancelled(world, kind, row));
            const purr_task_beside *b = beside_get(x, REF(kind, row));
            if (!purr_entity_is_null(task->owner) && !b->linked) { // None of its owner's tasks yet: found among the ones to look at
                loose++;
                if (!gone && b->list != IN_SOON) fault("a task its owner's tasks have not got is not among the ones to look at", kind, row, now);
            }
            if (gone) {
                if (e >= ending_count || ending[e].kind != kind || ending[e].row != row) fault("a task that ends was not found", kind, row, now);
                e++;
            } else if (task->wake <= now && !(x->far_skipped && soon_find(x, task->order) == PURR_WAIT_NONE)) {
                expected = room_for(expected, &room, count + 1u, sizeof *expected);
                expected[count++] = (purr_wait_due){kind, row, task->order, 0};
            }
        }
    }
    if (e != ending_count) fault("a task ends that should not", ending[e].kind, ending[e].row, now);
    if (loose != x->loose || (x->eager && loose)) fault("the tasks their owners' tasks have not got are miscounted", 0, loose, now);
    if (count > 1u) qsort(expected, count, sizeof *expected, due_compare);
    uint32_t at = 0;
    for (uint32_t i = 0; i < due_count; i++) {
        const purr_task *task = task_at(world, t, REF(due[i].kind, due[i].row));
        if (task->order != due[i].order) fault("a task to look at is not where it is said to be", due[i].kind, due[i].row, now);
        if (i && due[i - 1u].order >= due[i].order) fault("tasks to look at are out of the order they started in", due[i].kind, due[i].row, now);
        if (task->wake < 0 || task->wake > now) continue; // Looked at, and left as it is
        if (at >= count || expected[at].kind != due[i].kind || expected[at].row != due[i].row) fault("a task goes on out of its turn", due[i].kind, due[i].row, now);
        at++;
    }
    if (at != count) fault("a task whose time has come was not found", expected[at].kind, expected[at].row, now);
    free(expected);
}

// The rows a pass takes out, against the rows whose tasks have ended
static void leaving_check(void *world, const purr_task_tables *t, const purr_task_at *leaving, const uint32_t count, const int32_t now)
{
    uint32_t ended = 0;
    for (uint32_t kind = 0; kind < t->count; kind++) {
        if (!t->kinds[kind].columns) continue;
        const uint32_t rows = table_of(world, t, kind)->count;
        for (uint32_t row = 0; row < rows; row++) {
            if (task_at(world, t, REF(kind, row))->wake >= 0) continue;
            ended++;
            bool found = false;
            for (uint32_t i = 0; !found && i < count; i++) found = leaving[i].kind == kind && leaving[i].row == row;
            if (!found) fault("an ended task's row is not taken out", kind, row, now);
        }
    }
    if (ended != count) fault("a row is taken out whose task has not ended", count ? leaving[0].kind : 0u, count ? leaving[0].row : 0u, now);
}

bool purr_waits_pass(void *world, const purr_task_tables *t, const int32_t now, const purr_task_at **ending,
                     uint32_t *ending_count, const purr_wait_due **due, uint32_t *due_count)
{
    purr_waits *x = waits_of(world, t);
    purr_entities *entities = entities_of(world, t);
    scratch.ended_count = 0;
    scratch.holes_count = 0;
    if (x->built && now < x->passed) purr_waits_free(x); // A world set back to an earlier tick: made again
    if (!x->built) waits_make(world, t, (int64_t)now - 1);
    x->passing = 1u;
    soon_take_arrived(x);

    // The ones that end: their owner is gone, or they were stopped
    uint32_t n = 0;
    {
        uint32_t count;
        bool lost;
        const purr_entity *gone = purr_entities_gone(entities, &count, &lost);
        if (x->owner_count && lost) { // The table doesn't say which went: every owner is asked
            for (uint32_t i = 0; i < x->owner_room; i++) {
                const wait_owner *o = owner_get(x, i);
                if (!purr_entity_is_null(o->owner) && !purr_entity_alive(entities, o->owner)) n = chain_take(x, o->head, n);
            }
        } else if (x->owner_count) {
            for (uint32_t i = 0; i < count; i++) {
                if (purr_entity_alive(entities, gone[i])) continue; // (Away, and back)
                const uint32_t at = owner_find(x, gone[i]);
                if (at != OWNER_ABSENT) n = chain_take(x, owner_get(x, at)->head, n);
            }
        }
        if (x->loose && (count || lost)) n = loose_take(x, world, t, entities, gone, count, lost, n);
        if (count || lost) purr_entities_gone_clear(entities);
        purr_entities_watch_gone(entities);
    }
    for (uint32_t i = 0; i < x->stopped_count; i++) {
        const purr_task_at s = x->stopped[i];
        if (s.kind >= x->kinds || s.row >= x->beside[s.kind].count) continue;
        if (!t->cancelled || !t->cancelled(world, s.kind, s.row)) continue;
        scratch.ending = room_for(scratch.ending, &scratch.ending_room, n + 1u, sizeof *scratch.ending);
        scratch.ending[n++] = s;
    }
    x->stopped_count = 0;
    if (n > 1u) qsort(scratch.ending, n, sizeof *scratch.ending, at_compare);
    uint32_t kept = 0;
    for (uint32_t i = 0; i < n; i++) {
        const purr_task_at a = scratch.ending[i];
        if (kept && scratch.ending[kept - 1u].kind == a.kind && scratch.ending[kept - 1u].row == a.row) continue; // Twice over
        const purr_task *task = task_at(world, t, REF(a.kind, a.row));
        if (task->wake < 0) continue; // Ended already
        wait_out(x, REF(a.kind, a.row), task->order, PURR_WAIT_NONE); // It goes on no more
        scratch.ending[kept++] = a;
    }
    soon_close(x);
    *ending = scratch.ending;
    *ending_count = kept;

    // The ones to look at: those that were to be anyway, and the lists of the ticks since the last pass
    const int64_t since = (int64_t)now - x->passed;
    if (since >= 1 && x->bucket_count) {
        if (since <= 4) {
            for (int64_t tick = (int64_t)x->passed + 1; tick <= now; tick++) bucket_take(x, world, t, (int32_t)tick);
        } else { // Ticks went by with no pass: every list up to this tick's, the earliest first
            for (;;) {
                const wait_bucket *all = purr_page_data(x->buckets);
                bool any = false;
                int32_t least = 0;
                for (uint32_t i = 0; i < x->bucket_room; i++) {
                    if (!all[i].used || all[i].tick > now || (any && all[i].tick >= least)) continue;
                    least = all[i].tick;
                    any = true;
                }
                if (!any) break;
                bucket_take(x, world, t, least);
                if (!x->bucket_count) break;
            }
        }
    }
    set_passed(x, now);
    *due = soon_get(x);
    *due_count = x->soon_count;
    if (checking()) waits_check(world, t, now, *ending, kept, *due, x->soon_count);
    if (kept || x->soon_count || x->left_count) return true;
    x->passing = 0;
    return false;
}

static void ended_add(const uint32_t kind, const uint32_t row)
{
    scratch.ended = room_for(scratch.ended, &scratch.ended_room, scratch.ended_count + 1u, sizeof *scratch.ended);
    scratch.ended[scratch.ended_count++] = (purr_task_at){kind, row};
}

void purr_waits_went_far(void *world, const purr_task_tables *t, const uint32_t at, const uint32_t kind, const uint32_t row,
                         const uint32_t order, const int32_t wake)
{
    purr_waits *x = waits_of(world, t);
    const uint64_t ref = REF(kind, row);
    const purr_task *task = task_at(world, t, ref);
    wait_out(x, ref, task->order, at);
    if (wake < 0) { // It ended
        owner_drop(x, ref, task->owner);
        ended_add(kind, row);
        return;
    }
    wait_put(x, entities_of(world, t), ref, order, wake, task->owner, false);
}

void purr_waits_skip_far(void *world, const purr_task_tables *t, const uint32_t at, const uint32_t kind, const uint32_t row,
                         const uint32_t order)
{
    purr_waits *x = waits_of(world, t);
    const purr_wait_due *s = soon_get(x);
    uint32_t pos = at;
    if (pos >= x->soon_count || s[pos].order != order) pos = soon_find(x, order);
    if (pos == PURR_WAIT_NONE) return;
    if (s[pos].owner) {
        x->far_loose = room_for(x->far_loose, &x->far_loose_room, x->far_loose_count + 1u, sizeof *x->far_loose);
        x->far_loose[x->far_loose_count++] = s[pos];
    }
    hole_add(pos);
    x->far_skipped = 1u;
    (void)kind;
    (void)row;
}

void purr_waits_ended_early(void *world, const purr_task_tables *t, const uint32_t kind, const uint32_t row)
{
    purr_waits *x = waits_of(world, t);
    if (!x->built) return; // Made from the tables, which say it ended
    const uint64_t ref = REF(kind, row);
    const purr_task *task = task_at(world, t, ref);
    wait_out(x, ref, task->order, PURR_WAIT_NONE);
    owner_drop(x, ref, task->owner);
    left_add(x, kind, row);
}

// A kind's ended tasks, from its last row down. Tasks that started one after another and end together are in
// their rows' order, which is that order turned round: nothing to sort
static void leaving_order(purr_task_at *a, const uint32_t n)
{
    bool rising = true, falling = true;
    for (uint32_t i = 1; i < n && (rising || falling); i++) {
        if (a[i - 1u].row >= a[i].row) rising = false;
        if (a[i - 1u].row <= a[i].row) falling = false;
    }
    if (falling) return;
    if (!rising) {
        qsort(a, n, sizeof *a, leaving_compare);
        __atomic_add_fetch(&purr_waits_sorted, 1u, __ATOMIC_RELAXED);
        return;
    }
    for (uint32_t i = 0, j = n - 1u; i < j; i++, j--) {
        const purr_task_at swap = a[i];
        a[i] = a[j];
        a[j] = swap;
    }
}

uint32_t purr_waits_leaving(void *world, const purr_task_tables *t, const purr_task_at **out)
{
    purr_waits *x = waits_of(world, t);
    soon_close(x);
    x->passing = 0;
    soon_take_arrived(x); // The ones started during the pass: found from here on by when they started
    for (uint32_t i = 0; i < x->left_count; i++) ended_add(x->left[i].kind, x->left[i].row);
    x->left_count = 0;
    purr_task_at *ended = scratch.ended;
    uint32_t n = scratch.ended_count;
    bool one_kind = true;
    for (uint32_t i = 1; one_kind && i < n; i++) one_kind = ended[i].kind == ended[0].kind;
    if (one_kind) {
        if (n > 1u) leaving_order(ended, n);
    } else { // By kind, each kind's as they came, then each kind's from its last row down
        uint32_t *spans = scratch.spans = room_for(scratch.spans, &scratch.spans_room, t->count + 1u, sizeof *spans);
        purr_task_at *by_kind = scratch.by_kind = room_for(scratch.by_kind, &scratch.by_kind_room, n, sizeof *by_kind);
        memset(spans, 0, ((size_t)t->count + 1u) * sizeof *spans);
        for (uint32_t i = 0; i < n; i++) spans[ended[i].kind + 1u]++;
        for (uint32_t k = 0; k < t->count; k++) spans[k + 1u] += spans[k]; // Where each kind's begin
        for (uint32_t i = 0; i < n; i++) by_kind[spans[ended[i].kind]++] = ended[i]; // ...and now where each kind's end
        memcpy(ended, by_kind, (size_t)n * sizeof *ended);
        for (uint32_t k = 0, from = 0; k < t->count; from = spans[k++]) {
            if (spans[k] - from > 1u) leaving_order(ended + from, spans[k] - from);
        }
    }
    uint32_t kept = n ? 1u : 0u;
    for (uint32_t i = 1; i < n; i++) { // (None twice: a row is taken out once)
        if (ended[i].kind != ended[kept - 1u].kind || ended[i].row != ended[kept - 1u].row) ended[kept++] = ended[i];
    }
    n = kept;
    scratch.ended_count = n;
    // Where many rows go, each task to look at gets its place beside its row first: the tasks that move into the
    // rows that went are then renamed where they are, and not looked for by when they started
    x->placed = 0;
    if (x->soon_count && x->soon_count <= (uint32_t)INT32_MAX && (uint64_t)n * PLACE_EACH >= x->soon_count) soon_place(x);
    if (checking()) leaving_check(world, t, ended, n, x->passed);
    *out = ended;
    return n;
}

void purr_waits_remove(void *world, const purr_task_tables *t, const uint32_t kind, const uint32_t row)
{
    purr_waits *x = waits_of(world, t);
    purr_table *tasks = table_of(world, t, kind);
    const uint32_t last = tasks->count - 1u;
    purr_table_remove_row(tasks, t->kinds[kind].columns, row);
    if (!x->built) return;
    purr_table *beside = &x->beside[kind];
    if (beside->count != last + 1u) fault("a row taken out of a table something else wrote", kind, row, x->passed);
    if (row == last) {
        purr_table_remove_row(beside, &beside_columns, row);
        return;
    }
    // The last row's task is in this row now: whatever names it says so
    const purr_task_beside moved = *beside_get(x, REF(kind, last));
    purr_table_remove_row(beside, &beside_columns, row);
    const uint64_t to = REF(kind, row);
    if (moved.list == IN_BUCKET) {
        if (moved.prev != NONE) beside_mut(x, moved.prev)->next = to;
        if (moved.next != NONE) beside_mut(x, moved.next)->prev = to;
        if (moved.prev == NONE || moved.next == NONE) {
            wait_bucket *all = buckets_mut(x);
            wait_list *l = &(all + (bucket_find(x, moved.at) - all))->list;
            if (moved.prev == NONE) l->head = to;
            if (moved.next == NONE) l->tail = to;
        }
    } else if (moved.list == IN_SOON) {
        // Where purr_waits_leaving said it is, or found by when it started (it put the ones that joined during the
        // pass there too)
        const uint32_t order = task_at(world, t, to)->order;
        const uint32_t at = x->placed && !x->far_skipped ? (uint32_t)moved.at : soon_find(x, order);
        if (at < x->soon_count) soon_mut(x, x->soon_count)[at].row = row;
        else if (x->far_loose_count) {
            for (uint32_t i = 0; i < x->far_loose_count; i++) {
                if (x->far_loose[i].kind == kind && x->far_loose[i].row == last) {
                    x->far_loose[i].row = row;
                    break;
                }
            }
        }
    }
    if (moved.linked) {
        if (moved.owner_next != NONE) beside_mut(x, moved.owner_next)->owner_prev = to;
        if (moved.owner_prev != NONE) beside_mut(x, moved.owner_prev)->owner_next = to;
        else {
            const uint32_t i = owner_find(x, task_at(world, t, to)->owner);
            if (i != OWNER_ABSENT) owner_mut(x, i)->head = to;
        }
    }
    // A task stopped during the pass whose row is the one that moved is ended from here at the next pass. (One
    // that was stopped and ended in the same pass stays named by the row it had: the next pass asks of whatever
    // is there whether it was stopped, and ends nothing that was not.)
    for (uint32_t i = 0; i < x->stopped_count; i++) {
        if (x->stopped[i].kind == kind && x->stopped[i].row == last) x->stopped[i].row = row;
    }
}

uint32_t purr_waits_count(void *world, const purr_task_tables *t, const purr_entity owner, const uint32_t kind, const int32_t tick)
{
    purr_waits *x = waits_of(world, t);
    if (!x->built) waits_make(world, t, (int64_t)tick - 1);
    if (!x->eager) eager_make(x, world, t);
    const uint32_t i = owner_find(x, owner);
    if (i == OWNER_ABSENT) return 0;
    uint32_t count = 0;
    for (uint64_t ref = owner_get(x, i)->head; ref != NONE; ref = beside_get(x, ref)->owner_next) {
        if (kind != PURR_TASK_ANY && (uint32_t)(ref >> 32) != kind) continue;
        if (t->cancelled && t->cancelled(world, (uint32_t)(ref >> 32), (uint32_t)ref)) continue; // Stopped: it goes on no more
        count++;
    }
    return count;
}

uint32_t purr_waits_owned(void *world, const purr_task_tables *t, const purr_entity owner, const uint32_t kind, const int32_t tick,
                          const purr_task_at **out)
{
    purr_waits *x = waits_of(world, t);
    if (!x->built) waits_make(world, t, (int64_t)tick - 1);
    if (!x->eager) eager_make(x, world, t);
    *out = scratch.owned;
    const uint32_t i = owner_find(x, owner);
    if (i == OWNER_ABSENT) return 0;
    uint32_t count = 0;
    for (uint64_t ref = owner_get(x, i)->head; ref != NONE; ref = beside_get(x, ref)->owner_next) {
        if (kind != PURR_TASK_ANY && (uint32_t)(ref >> 32) != kind) continue;
        if (t->cancelled && t->cancelled(world, (uint32_t)(ref >> 32), (uint32_t)ref)) continue;
        scratch.owned = room_for(scratch.owned, &scratch.owned_room, count + 1u, sizeof *scratch.owned);
        scratch.owned[count++] = (purr_task_at){(uint32_t)(ref >> 32), (uint32_t)ref};
    }
    if (count > 1u) qsort(scratch.owned, count, sizeof *scratch.owned, at_compare);
    *out = scratch.owned;
    return count;
}
