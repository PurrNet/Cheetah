#include "purr/entity.h"
#include "purr/page.h"
#include "purr/text.h"
#include "purr/time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS (1u << PURR_ENTITY_PAGE_SHIFT)
#define PAGE_BYTES (SLOTS * (uint32_t)sizeof(purr_entity_slot))
#define INDEX_SHIFT 8u
#define INDEX_ENTRIES (1u << INDEX_SHIFT)
#define BIRTH_SHIFT 6u
#define BIRTH_ENTRIES (1u << BIRTH_SHIFT)

// Every entry in `t->births` shares `birth == t->key_clock`, so each entry stores only its lineage and state (16 B),
// fitting 64 entries into a single 1 KiB pooled page instead of 6 KiB.
typedef struct birth_entry
{
    uint64_t lineage;
    uint32_t state, slot;
} birth_entry;
_Static_assert(sizeof(purr_entity) == 16, "logical entity key layout");
_Static_assert(sizeof(purr_entity_slot) == 32, "entity storage has no padding");
_Static_assert(sizeof(birth_entry) == 16, "compact birth entry layout");
#define BIRTH_PAGE_BYTES (BIRTH_ENTRIES * (uint32_t)sizeof(birth_entry))
// The slots' index: 0 where there's nothing, PLACE_TOMB where a key was, else the slot under half the key's hash
// (place_tag, which is neither)
#define PLACES_BYTES (INDEX_ENTRIES * (uint32_t)sizeof(uint64_t))
#define PLACE_TOMB (UINT64_C(1) << 32)
// Two kinds of table have this shape. The births keep their lineages (birth_entry, all at `t->key_clock`), as a key
// stays among them after its slot is another's. The slots' index doesn't: the key is in the slot, so an entry is the
// slot and half the key's hash, which tells nearly every other key from it before the slot is read. That's a third of
// the bytes, and a tick that makes and destroys a few dozen entities writes to nearly every page of the index, each a
// copy where a kept tick has it.
struct purr_entity_index
{
    uint64_t capacity;
    uint32_t page_bytes; // BIRTH_PAGE_BYTES or PLACES_BYTES
    uint32_t page_shift; // BIRTH_SHIFT or INDEX_SHIFT
    // Sum modulo 2^64 over distinct keys, independent of placement and insertion order.
    // The birth registry contributes this to every world hash, even after its entities die.
    uint64_t key_sum;
    uint32_t count, tombs;
    struct purr_entity_index *previous;
    purr_page *page[];
};

// An order is of the table it was made in and of every copy of that table (purr_entities_copy), until each
// changes which entities it has: they share it, and the last to let go frees it. Nothing writes one once made.
struct purr_entity_order
{
    uint32_t refs; // Tables that have it as theirs or as one they retired
    uint32_t count;
    const uint32_t *slots; // A subset's (purr_entities_ordered_archetypes_slots): each key's slot, after the keys
    purr_entity keys[];
};

// One a table's change put aside: borrowed arrays stay valid until the table settles
struct purr_entity_retired_order
{
    struct purr_entity_retired_order *next;
    struct purr_entity_order *order;
};

// The runs of rows a subset's entities are in (purr_entities_ordered_archetype_spans): of the table they were made
// in and of every copy of it, as an order is, and nothing writes one once made.
struct purr_entity_spans
{
    uint32_t refs;
    uint32_t count;
    purr_entity_span run[];
};

// One a table made again: borrowed, so it stays until the table settles
struct purr_entity_retired_spans
{
    struct purr_entity_retired_spans *next;
    struct purr_entity_spans *runs;
};

struct purr_entity_filtered_order
{
    struct purr_entity_filtered_order *next;
    struct purr_entity_order *order;
    uint64_t at;   // The table's changes `order` has taken in (purr_entity_order_log)
    uint32_t idle; // Settles since it was asked for, while it lacked some
    uint32_t count;
    // Where its entities' rows were when the table had written its slots `runs_at` times (purr_entities.moves):
    // every key of the subset and every place is in the slots, so these are the runs for as long as that's the count
    struct purr_entity_spans *runs;
    uint64_t runs_at;
    uint32_t archetypes[];
};

// What came, went or changed archetype since an order was made. A world with tens of thousands of entities has a
// few dozen come and go in a tick, and sorting every one of them again for each set of archetypes its systems go
// through was most of such a tick: an order asked for after changes is the one before with those taken in
// (order_follow), which costs a copy. The table's own, as its orders are: nothing of it is in the hash or the bytes.
#define ORDER_ABSENT 0xFFFFFFFDu // The archetype of one that isn't alive here, in a change
#define ORDER_LOG_MOST 65536u    // Changes kept at most: past them every order is made from the slots again
#define ORDER_IDLE_MOST 4u       // Settles an order nobody asks for keeps the changes it lacks
#define ORDER_COPY_MOST 4096u    // Changes a copy of the table takes with the orders that lack them
typedef struct order_change
{
    purr_entity key;
    uint32_t slot, was, now; // Its slot, and the archetype it had and has
} order_change;
struct purr_entity_order_log
{
    uint64_t first; // Changes there were before entries[0]
    uint32_t count, room;
    order_change *entries;
    uint64_t full_at; // What `ordered` has taken in, as a subset's `at`
    uint32_t full_idle;
};

static struct purr_entity_order *order_retain(struct purr_entity_order *order)
{
    if (order)
        __atomic_add_fetch(&order->refs, 1u, __ATOMIC_RELAXED);
    return order;
}
static void order_release(struct purr_entity_order *order)
{
    if (order && __atomic_sub_fetch(&order->refs, 1u, __ATOMIC_ACQ_REL) == 0u)
        free(order);
}
// The table's reference becomes its retired list's
static void order_retire(purr_entities *t, struct purr_entity_order *order)
{
    struct purr_entity_retired_order *retired = purr_alloc(sizeof *retired);
    retired->next = t->retired_order;
    retired->order = order;
    t->retired_order = retired;
}
static void filtered_invalidate(purr_entities *t)
{
    for (struct purr_entity_filtered_order *f = t->filtered_order; f; f = f->next)
    {
        if (!f->order)
            continue;
        order_retire(t, f->order);
        f->order = NULL;
    }
}
static struct purr_entity_spans *runs_retain(struct purr_entity_spans *runs)
{
    if (runs)
        __atomic_add_fetch(&runs->refs, 1u, __ATOMIC_RELAXED);
    return runs;
}
static void runs_release(struct purr_entity_spans *runs)
{
    if (runs && __atomic_sub_fetch(&runs->refs, 1u, __ATOMIC_ACQ_REL) == 0u)
        free(runs);
}
static void retired_runs_free(struct purr_entity_retired_spans *retired)
{
    while (retired)
    {
        struct purr_entity_retired_spans *next = retired->next;
        runs_release(retired->runs);
        free(retired);
        retired = next;
    }
}
static void filtered_free(struct purr_entity_filtered_order *f)
{
    while (f)
    {
        struct purr_entity_filtered_order *next = f->next;
        order_release(f->order);
        runs_release(f->runs);
        free(f);
        f = next;
    }
}

static void order_lock(purr_entities *t)
{
    while (__atomic_exchange_n(&t->order_lock, 1u, __ATOMIC_ACQUIRE))
        purr_yield();
}
static void order_unlock(purr_entities *t) { __atomic_store_n(&t->order_lock, 0u, __ATOMIC_RELEASE); }
static void order_watch_refresh(purr_entities *t)
{
    if (t->ordered)
    {
        t->order_watch_all = true;
        t->order_watch_bits = UINT64_MAX;
        return;
    }
    uint64_t bits = 0u;
    bool all = false;
    for (const struct purr_entity_filtered_order *f = t->filtered_order; f; f = f->next)
    {
        if (!f->order)
            continue;
        for (uint32_t i = 0; i < f->count; i++)
        {
            if (f->archetypes[i] < 64u)
                bits |= UINT64_C(1) << f->archetypes[i];
            else
                all = true;
        }
    }
    t->order_watch_bits = bits;
    t->order_watch_all = all;
}

static void order_invalidate(purr_entities *t)
{
    filtered_invalidate(t);
    if (t->ordered)
    {
        order_retire(t, t->ordered);
        t->ordered = NULL;
    }
    t->order_watch_bits = 0u;
    t->order_watch_all = false;
}

static uint64_t order_log_end(const purr_entities *t)
{
    return t->order_log ? t->order_log->first + t->order_log->count : 0u;
}
static void order_log_free(purr_entities *t)
{
    if (t->order_log)
        free(t->order_log->entries);
    free(t->order_log);
    t->order_log = NULL;
}

// The entity in `slot` came, went or changed archetype (ORDER_ABSENT for one not alive): written down for the
// orders there are, which take it in when they're next asked for. Under the order lock, as every change is.
static void order_changed(purr_entities *t, const purr_entity key, const uint32_t slot, const uint32_t was,
                          const uint32_t now)
{
    if (was == now)
        return;
    if (!t->order_watch_all)
    {
        const bool w_in = was < 64u && ((t->order_watch_bits >> was) & 1u) != 0u;
        const bool n_in = now < 64u && ((t->order_watch_bits >> now) & 1u) != 0u;
        if (!w_in && !n_in)
            return;
    }
    struct purr_entity_order_log *log = t->order_log;
    if (!log)
    {
        log = t->order_log = purr_alloc_zeroed(1, sizeof *log);
    }
    if (log->count == ORDER_LOG_MOST)
    {
        // More than an order would take in: they're all made again
        order_invalidate(t);
        log->first += log->count;
        log->count = 0;
        return;
    }
    if (log->count == log->room)
    {
        const uint32_t room = log->room ? log->room * 2u : 64u;
        order_change *grown = purr_alloc((size_t)room * sizeof *grown);
        if (log->count)
            memcpy(grown, log->entries, (size_t)log->count * sizeof *grown);
        free(log->entries);
        log->entries = grown;
        log->room = room;
    }
    log->entries[log->count++] = (order_change){key, slot, was, now};
}

static bool admitted_archetype(const uint32_t *arches, uint32_t n, uint32_t arch);

// A subset's archetypes, to ask of many: an order made from the slots asks of every slot the table has, twice, and
// one that follows the log of every change in it, and searching the list for each was most of what either cost
// where few of them are the subset's (a level of 10,000 entities come: 3 to 7 ns for each of them, for every
// subset some system asks for). Most are past the list's last: an entity that's not alive here, or one with no
// archetype yet. The rest are a bit of a table made once, where the list's last is one of the first 2,048; a list
// that goes further is searched as before. The list is in rising order, as the search has it, and the answer is
// the search's for every archetype.
typedef struct admitted_set
{
    const uint32_t *arches;
    uint32_t n, most;
    bool mapped;
    uint64_t bits[32];
} admitted_set;
static void admitted_start(admitted_set *set, const uint32_t *arches, const uint32_t n)
{
    set->arches = arches;
    set->n = n;
    set->most = n ? arches[n - 1u] : 0u;
    set->mapped = n && set->most < 64u * (uint32_t)(sizeof set->bits / sizeof set->bits[0]);
    if (!set->mapped)
        return;
    memset(set->bits, 0, sizeof set->bits);
    for (uint32_t i = 0; i < n; i++)
        set->bits[arches[i] >> 6] |= UINT64_C(1) << (arches[i] & 63u);
}
static inline bool admitted(const admitted_set *set, const uint32_t arch)
{
    if (!set->n || arch > set->most)
        return false;
    if (set->mapped)
        return (set->bits[arch >> 6] >> (arch & 63u)) & 1u;
    return admitted_archetype(set->arches, set->n, arch);
}

// A change that puts an entity into an order or takes it out, in the order the changes were made
typedef struct order_event
{
    purr_entity key; // First: compared as the keys are
    uint32_t slot, seq;
    bool add;
} order_event;
static inline bool order_event_less(const order_event a, const order_event b)
{
    if (a.key.birth != b.key.birth)
        return a.key.birth < b.key.birth;
    if (a.key.lineage != b.key.lineage)
        return a.key.lineage < b.key.lineage;
    return a.seq < b.seq;
}
static void order_events_sort(order_event *a, const uint32_t n)
{
    bool sorted = true;
    for (uint32_t i = 1; i < n; i++)
    {
        if (order_event_less(a[i], a[i - 1u]))
        {
            sorted = false;
            break;
        }
    }
    if (sorted)
        return;
    if (n <= 32u)
    {
        for (uint32_t i = 1; i < n; i++)
        {
            const order_event v = a[i];
            uint32_t j = i;
            while (j > 0 && order_event_less(v, a[j - 1u]))
            {
                a[j] = a[j - 1u];
                j--;
            }
            a[j] = v;
        }
        return;
    }
    // Heapsort: O(n log n) worst case, zero allocation, inlined comparator
    for (uint32_t start = n / 2u; start-- > 0;)
    {
        uint32_t root = start;
        const order_event v = a[root];
        for (;;)
        {
            uint32_t child = root * 2u + 1u;
            if (child >= n)
                break;
            if (child + 1u < n && order_event_less(a[child], a[child + 1u]))
                child++;
            if (!order_event_less(v, a[child]))
                break;
            a[root] = a[child];
            root = child;
        }
        a[root] = v;
    }
    for (uint32_t end = n; --end > 0;)
    {
        const order_event v = a[end];
        a[end] = a[0];
        uint32_t root = 0;
        for (;;)
        {
            uint32_t child = root * 2u + 1u;
            if (child >= end)
                break;
            if (child + 1u < end && order_event_less(a[child], a[child + 1u]))
                child++;
            if (!order_event_less(v, a[child]))
                break;
            a[root] = a[child];
            root = child;
        }
        a[root] = v;
    }
}

#define ORDER_ARCH_MOVES_MOST 4096u
static void arch_moved(purr_entities *t, const uint32_t arch, const uint64_t move)
{
    if (arch >= PURR_ARCHETYPE_AWAY)
        return;
    if (arch >= ORDER_ARCH_MOVES_MOST)
    {
        t->arch_moves_high = move;
        return;
    }
    if (arch >= t->arch_moves_count)
    {
        uint32_t room = t->arch_moves_count ? t->arch_moves_count : 16u;
        while (room <= arch)
            room *= 2u;
        if (room > ORDER_ARCH_MOVES_MOST)
            room = ORDER_ARCH_MOVES_MOST;
        t->arch_moves = purr_realloc(t->arch_moves, (size_t)t->arch_moves_count * sizeof *t->arch_moves,
                                     (size_t)room * sizeof *t->arch_moves);
        memset(t->arch_moves + t->arch_moves_count, 0, (size_t)(room - t->arch_moves_count) * sizeof *t->arch_moves);
        t->arch_moves_count = room;
    }
    t->arch_moves[arch] = move;
}
static inline bool arches_moved_since(const purr_entities *t, const uint32_t *arches, const uint32_t n,
                                      const uint64_t since)
{
    for (uint32_t i = 0; i < n; i++)
    {
        const uint32_t a = arches[i];
        const uint64_t m = a < t->arch_moves_count ? t->arch_moves[a] : (a >= ORDER_ARCH_MOVES_MOST ? t->arch_moves_high : 0u);
        if (m > since)
            return true;
    }
    return false;
}

// `old`, which has taken in `at` of the table's changes, with the later ones: the entities of `arches` (every
// alive one for none) in the keys' order, as sorting the slots would give them. `old` itself where none of the
// changes is its own; NULL where the changes don't fit it, and it's made from the slots.
static struct purr_entity_order *order_follow(const purr_entities *t, struct purr_entity_order *old, const uint64_t at,
                                              const uint32_t *arches, const uint32_t n)
{
    const struct purr_entity_order_log *log = t->order_log;
    const uint32_t from = (uint32_t)(at - log->first), pending = log->count - from;
    order_event stack_events[128];
    order_event *events = pending <= 128u ? stack_events : purr_alloc((size_t)pending * sizeof *events);
    uint32_t count = 0;
    admitted_set set;
    admitted_start(&set, arches, arches ? n : 0u);
    for (uint32_t i = from; i < log->count; i++)
    {
        const order_change *c = &log->entries[i];
        const bool before = c->was != ORDER_ABSENT && (!arches || admitted(&set, c->was));
        const bool after = c->now != ORDER_ABSENT && (!arches || admitted(&set, c->now));
        if (before != after)
            events[count++] = (order_event){c->key, c->slot, i, after};
    }
    if (!count)
    {
        if (events != stack_events)
            free(events);
        return old;
    }
    if (count > 1u)
        order_events_sort(events, count);
    // An entity's first change says whether the order has it, its last whether it stays
    uint32_t gone = 0, come = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        gone += (!i || !purr_entity_equal(events[i - 1u].key, events[i].key)) && !events[i].add;
        come += (i + 1u == count || !purr_entity_equal(events[i + 1u].key, events[i].key)) && events[i].add;
    }
    if (gone > old->count || (!gone && !come))
    {
        if (events != stack_events)
            free(events);
        return gone ? NULL : old; // (Came and went again between two askings: as it was)
    }
    const uint32_t made = old->count - gone + come;
    const bool slotted = old->slots != NULL;
    const uint64_t each = sizeof(purr_entity) + (slotted ? sizeof(uint32_t) : 0u);
    if ((uint64_t)made * each > SIZE_MAX - sizeof(struct purr_entity_order))
        purr_out_of_memory();
    struct purr_entity_order *order = purr_alloc(sizeof *order + (size_t)made * (size_t)each);
    uint32_t *slots = slotted ? (uint32_t *)(order->keys + made) : NULL;
    order->refs = 1u;
    order->count = made;
    order->slots = slots;
    uint32_t in = 0, out = 0;
    bool fits = true;
    for (uint32_t i = 0; i < count && fits;)
    {
        uint32_t last = i;
        while (last + 1u < count && purr_entity_equal(events[last + 1u].key, events[i].key))
            last++;
        const purr_entity key = events[i].key;
        // The keys before it are as they were
        uint32_t begin = in, end = old->count;
        while (begin < end)
        {
            const uint32_t mid = begin + (end - begin) / 2u;
            if (purr_entity_compare(old->keys[mid], key) < 0)
                begin = mid + 1u;
            else
                end = mid;
        }
        const uint32_t kept = begin - in;
        const bool has = begin < old->count && purr_entity_equal(old->keys[begin], key);
        fits = has == !events[i].add && out + kept + events[last].add <= made;
        if (!fits)
            break;
        if (kept)
        {
            memcpy(order->keys + out, old->keys + in, (size_t)kept * sizeof *order->keys);
            if (slotted)
                memcpy(slots + out, old->slots + in, (size_t)kept * sizeof *slots);
            out += kept;
        }
        in = begin + has;
        if (events[last].add)
        {
            order->keys[out] = key;
            if (slotted)
                slots[out] = events[last].slot;
            out++;
        }
        i = last + 1u;
    }
    fits = fits && out + (old->count - in) == made;
    if (fits && in < old->count)
    {
        memcpy(order->keys + out, old->keys + in, (size_t)(old->count - in) * sizeof *order->keys);
        if (slotted)
            memcpy(slots + out, old->slots + in, (size_t)(old->count - in) * sizeof *slots);
    }
    if (events != stack_events)
        free(events);
    if (!fits)
    {
        free(order);
        return NULL;
    }
    return order;
}

// The order at `*order`, which has taken in `at` changes, as the table is now: itself, the one that follows it,
// or none where it has to be made from the slots. One it replaces stays until the table settles, as borrowed.
static void order_update(purr_entities *t, struct purr_entity_order **order, const uint64_t at, const uint32_t *arches,
                         const uint32_t n)
{
    const struct purr_entity_order_log *log = t->order_log;
    if (!*order || !log || at == log->first + log->count)
        return;
    struct purr_entity_order *next = at >= log->first ? order_follow(t, *order, at, arches, n) : NULL;
    if (next == *order)
        return;
    order_retire(t, *order);
    *order = next;
}
static void retired_free(struct purr_entity_retired_order *retired)
{
    while (retired)
    {
        struct purr_entity_retired_order *next = retired->next;
        order_release(retired->order);
        free(retired);
        retired = next;
    }
}
static int entity_compare_qsort(const void *a, const void *b);

const purr_entity *purr_entities_ordered(const purr_entities *entities, uint32_t *count)
{
    // This cache is derived machine-local metadata, as page hash caches are.
    purr_entities *t = (purr_entities *)entities;
    order_lock(t);
    if (t->order_log)
        order_update(t, &t->ordered, t->order_log->full_at, NULL, 0);
    if (t->order_log && (t->order_log->full_at != order_log_end(t) || t->order_log->full_idle))
    {
        t->orders_as = 0u;
        t->order_log->full_at = order_log_end(t);
        t->order_log->full_idle = 0;
    }
    if (!t->ordered)
    {
        t->orders_as = 0u;
        uint32_t n = 0;
        for (uint32_t at = 0; at < t->next_unused; at++)
            n += purr_entity_slot_of(t, at)->state == PURR_ENTITY_ALIVE;
        if ((uint64_t)n * sizeof(purr_entity) > SIZE_MAX - sizeof(struct purr_entity_order))
            purr_out_of_memory();
        struct purr_entity_order *order = purr_alloc(sizeof *order + (size_t)n * sizeof(purr_entity));
        order->refs = 1u;
        order->count = n;
        order->slots = NULL;
        uint32_t out = 0;
        for (uint32_t at = 0; at < t->next_unused; at++)
        {
            const purr_entity_slot *slot = purr_entity_slot_of(t, at);
            if (slot->state == PURR_ENTITY_ALIVE)
                order->keys[out++] = slot->entity;
        }
        if (n > 1u)
            qsort(order->keys, n, sizeof(purr_entity), entity_compare_qsort);
        t->ordered = order;
        t->order_watch_all = true;
        t->order_watch_bits = UINT64_MAX;
    }
    *count = t->ordered->count;
    const purr_entity *keys = t->ordered->keys;
    order_unlock(t);
    return keys;
}

static bool admitted_archetype(const uint32_t *arches, uint32_t n, uint32_t arch)
{
    uint32_t begin = 0, end = n;
    while (begin < end)
    {
        const uint32_t mid = begin + (end - begin) / 2u;
        if (arches[mid] < arch)
            begin = mid + 1u;
        else
            end = mid;
    }
    return begin < n && arches[begin] == arch;
}

typedef struct ordered_slot
{
    purr_entity key; // First: sorted with the keys' comparison
    uint32_t slot;
} ordered_slot;

// The table's subset of these archetypes, with its order as the table is now. The table's orders are locked.
static struct purr_entity_filtered_order *filtered_ordered(purr_entities *t, const uint32_t *arches, const uint32_t n)
{
    if ((uint64_t)n * sizeof(uint32_t) > SIZE_MAX - sizeof(struct purr_entity_filtered_order))
        purr_out_of_memory();
    struct purr_entity_filtered_order *f = t->filtered_order;
    while (f && (f->count != n || memcmp(f->archetypes, arches, (size_t)n * sizeof *arches)))
        f = f->next;
    if (!f)
    {
        f = purr_alloc(sizeof *f + (size_t)n * sizeof *arches);
        f->next = t->filtered_order;
        f->order = NULL;
        f->count = n;
        f->runs = NULL;
        f->runs_at = 0;
        memcpy(f->archetypes, arches, (size_t)n * sizeof *arches);
        __atomic_store_n(&t->filtered_order, f, __ATOMIC_RELEASE); // (Read with no lock: spans_ready)
    }
    order_update(t, &f->order, f->at, f->archetypes, n);
    if (!f->order || f->at != order_log_end(t) || f->idle)
        t->orders_as = 0u;
    f->at = order_log_end(t);
    f->idle = 0;
    if (!f->order)
    {
        admitted_set set;
        admitted_start(&set, f->archetypes, n);
        uint32_t selected = 0;
        for (uint32_t at = 0; at < t->next_unused; at++)
        {
            const purr_entity_slot *slot = purr_entity_slot_of(t, at);
            selected += slot->state == PURR_ENTITY_ALIVE && admitted(&set, slot->archetype);
        }
        const uint64_t each = sizeof(purr_entity) + sizeof(uint32_t);
        if ((uint64_t)selected * each > SIZE_MAX - sizeof(struct purr_entity_order) ||
            (uint64_t)selected * sizeof(ordered_slot) > SIZE_MAX)
            purr_out_of_memory();
        struct purr_entity_order *order = purr_alloc(sizeof *order + (size_t)selected * (size_t)each);
        ordered_slot *sorted = selected ? purr_alloc((size_t)selected * sizeof *sorted) : NULL;
        uint32_t *order_slots = (uint32_t *)(order->keys + selected);
        order->refs = 1u;
        order->count = selected;
        order->slots = order_slots;
        uint32_t out = 0;
        for (uint32_t at = 0; at < t->next_unused; at++)
        {
            const purr_entity_slot *slot = purr_entity_slot_of(t, at);
            if (slot->state == PURR_ENTITY_ALIVE && admitted(&set, slot->archetype))
            {
                sorted[out].key = slot->entity;
                sorted[out++].slot = at;
            }
        }
        if (selected > 1u)
            qsort(sorted, selected, sizeof *sorted, entity_compare_qsort);
        for (uint32_t i = 0; i < selected; i++)
        {
            order->keys[i] = sorted[i].key;
            order_slots[i] = sorted[i].slot;
        }
        free(sorted);
        f->order = order;
        order_watch_refresh(t);
    }
    return f;
}

const purr_entity *purr_entities_ordered_archetypes_slots(const purr_entities *entities, const uint32_t *arches,
                                                          uint32_t n, uint32_t *count, const uint32_t **slots)
{
    *count = 0;
    *slots = NULL;
    if (!n)
        return NULL;
    purr_entities *t = (purr_entities *)entities;
    order_lock(t);
    const struct purr_entity_filtered_order *f = filtered_ordered(t, arches, n);
    *count = f->order->count;
    *slots = f->order->slots;
    const purr_entity *keys = f->order->keys;
    order_unlock(t);
    return keys;
}

// The runs a subset has, where they're of the table as it is, found with no lock: a query asked for by each of a
// system's rows, on every thread, is asked for over and over while nothing moves, and threads that take turns at a lock
// for it wait for each other instead. A subset stays where it is once it's in the list, its runs are never written once
// they're there, and ones that are replaced stay until the table settles; `runs_at` is written after the runs it's of.
static const struct purr_entity_spans *spans_ready(const purr_entities *t, const uint32_t *arches, const uint32_t n)
{
    const uint64_t moves = __atomic_load_n(&t->moves, __ATOMIC_ACQUIRE);
    const struct purr_entity_filtered_order *f = __atomic_load_n(&t->filtered_order, __ATOMIC_ACQUIRE);
    while (f && (f->count != n || memcmp(f->archetypes, arches, (size_t)n * sizeof *arches)))
        f = f->next;
    if (!f || __atomic_load_n(&f->runs_at, __ATOMIC_ACQUIRE) != moves)
        return NULL;
    return __atomic_load_n(&f->runs, __ATOMIC_ACQUIRE);
}

const purr_entity_span *purr_entities_ordered_archetype_spans(const purr_entities *entities, const uint32_t *arches,
                                                            uint32_t n, uint32_t *count)
{
    *count = 0;
    if (!n)
        return NULL;
    const struct purr_entity_spans *ready = spans_ready(entities, arches, n);
    if (ready)
    {
        *count = ready->count;
        return ready->run;
    }
    purr_entities *t = (purr_entities *)entities;
    order_lock(t);
    struct purr_entity_filtered_order *f = t->filtered_order;
    while (f && (f->count != n || memcmp(f->archetypes, arches, (size_t)n * sizeof *arches)))
        f = f->next;
    // Read before the slots are: a slot written while the runs are made (an entity made by a system on another
    // thread, which is in no order yet) leaves them made at a count that's no longer the table's, and made again
    const uint64_t moves = __atomic_load_n(&t->moves, __ATOMIC_ACQUIRE);
    if (f && f->runs && f->runs_at != moves && !arches_moved_since(t, f->archetypes, n, f->runs_at))
    {
        t->orders_as = 0u;
        __atomic_store_n(&f->runs_at, moves, __ATOMIC_RELEASE);
        if (f->order)
        {
            f->at = order_log_end(t);
            f->idle = 0;
        }
    }
    if (!f || !f->runs || f->runs_at != moves)
    {
        f = filtered_ordered(t, arches, n);
        t->orders_as = 0u;
        const struct purr_entity_order *order = f->order;
        uint32_t room = 16u, made = 0;
        struct purr_entity_spans *runs = purr_alloc(sizeof *runs + (size_t)room * sizeof *runs->run);
        purr_entity_span *last = NULL;
        for (uint32_t i = 0; i < order->count; i++)
        {
            const purr_location at = purr_entity_location_at(t, order->slots[i], order->keys[i]);
            if (last && at.archetype == last->archetype && at.row == last->row + last->count)
            {
                last->count++;
                continue;
            }
            last = NULL; // One with no place here is in no run, and ends the one before it
            if (!admitted_archetype(f->archetypes, n, at.archetype))
                continue;
            if (made == room)
            {
                if (room > (UINT32_MAX - (uint32_t)sizeof *runs) / (2u * (uint32_t)sizeof *runs->run))
                    purr_out_of_memory();
                runs = purr_realloc(runs, sizeof *runs + (size_t)room * sizeof *runs->run,
                                    sizeof *runs + (size_t)room * 2u * sizeof *runs->run);
                room *= 2u;
            }
            last = &runs->run[made++];
            *last = (purr_entity_span){at.archetype, at.row, 1u};
        }
        runs->refs = 1u;
        runs->count = made;
        if (f->runs) // Borrowed, maybe: it stays until the table settles
        {
            struct purr_entity_retired_spans *retired = purr_alloc(sizeof *retired);
            retired->next = t->retired_spans;
            retired->runs = f->runs;
            t->retired_spans = retired;
        }
        __atomic_store_n(&f->runs, runs, __ATOMIC_RELEASE);
        __atomic_store_n(&f->runs_at, moves, __ATOMIC_RELEASE);
    }
    *count = f->runs->count;
    const purr_entity_span *run = f->runs->run;
    order_unlock(t);
    return run;
}

const purr_entity *purr_entities_ordered_archetypes(const purr_entities *entities, const uint32_t *arches, uint32_t n,
                                                    uint32_t *count)
{
    const uint32_t *slots;
    return purr_entities_ordered_archetypes_slots(entities, arches, n, count, &slots);
}

static _Noreturn void identity_failure(const char *reason)
{
    fprintf(stderr, "purr: entity identity error: %s\n", reason);
    abort();
}

static uint32_t index_pages(const struct purr_entity_index *m)
{
    const uint64_t per = UINT64_C(1) << m->page_shift;
    return (uint32_t)((m->capacity + per - 1u) >> m->page_shift);
}

static struct purr_entity_index *index_new(uint64_t capacity, uint32_t page_bytes, uint32_t page_shift)
{
    const uint64_t per = UINT64_C(1) << page_shift;
    const uint64_t pages = (capacity + per - 1u) >> page_shift;
    if (pages > UINT32_MAX || pages > (SIZE_MAX - sizeof(struct purr_entity_index)) / sizeof(purr_page *))
        purr_out_of_memory();
    struct purr_entity_index *m = purr_alloc_zeroed(1, sizeof *m + (size_t)pages * sizeof(purr_page *));
    m->capacity = capacity;
    m->page_bytes = page_bytes;
    m->page_shift = page_shift;
    return m;
}

static void index_free(struct purr_entity_index *m)
{
    while (m)
    {
        struct purr_entity_index *old = m->previous;
        for (uint32_t p = 0; p < index_pages(m); p++)
            purr_page_release(m->page[p], 1);
        free(m);
        m = old;
    }
}

static void index_settle(struct purr_entity_index *m)
{
    if (!m)
        return;
    index_free(m->previous);
    m->previous = NULL;
}

static struct purr_entity_index *index_copy(const struct purr_entity_index *from)
{
    if (!from)
        return NULL;
    struct purr_entity_index *to = index_new(from->capacity, from->page_bytes, from->page_shift);
    to->count = from->count;
    to->tombs = from->tombs;
    to->key_sum = from->key_sum;
    for (uint32_t p = 0; p < index_pages(from); p++)
    {
        to->page[p] = from->page[p];
        if (to->page[p])
            purr_page_retain(to->page[p]);
    }
    return to;
}

// A retained rollback slot can already own exactly the same lookup pages.
// Its growth chain has been settled. Keep the private allocation when it fits.
static struct purr_entity_index *index_replace(struct purr_entity_index *to, const struct purr_entity_index *from)
{
    if (!to || !from || to->capacity != from->capacity || to->page_shift != from->page_shift)
    {
        index_free(to);
        return index_copy(from);
    }
    to->count = from->count;
    to->tombs = from->tombs;
    to->key_sum = from->key_sum;
    const uint32_t pages = index_pages(from);
    const size_t bytes = (size_t)pages * sizeof *from->page;
    if (!memcmp(to->page, from->page, bytes))
        return to;
    for (uint32_t p = 0; p < pages; ++p)
    {
        if (to->page[p] == from->page[p])
            continue;
        if (from->page[p])
            purr_page_retain(from->page[p]);
        purr_page_release(to->page[p], 1);
        to->page[p] = from->page[p];
    }
    return to;
}

static const birth_entry *births_at(const struct purr_entity_index *m, uint64_t at)
{
    const purr_page *p = __atomic_load_n(&m->page[at >> BIRTH_SHIFT], __ATOMIC_ACQUIRE);
    return p ? (const birth_entry *)purr_page_data(p) + (at & (BIRTH_ENTRIES - 1u)) : NULL;
}

static birth_entry *births_change(struct purr_entity_index *m, uint64_t at)
{
    const uint32_t p = (uint32_t)(at >> BIRTH_SHIFT);
    purr_page *page = m->page[p];
    if (!page)
    {
        page = purr_page_new(BIRTH_PAGE_BYTES);
        __atomic_store_n(&m->page[p], page, __ATOMIC_RELEASE);
    }
    else if (purr_page_refs(page) != 1u)
    {
        page = purr_page_own_copy(page, 1, BIRTH_PAGE_BYTES);
        __atomic_store_n(&m->page[p], page, __ATOMIC_RELEASE);
    }
    return (birth_entry *)purr_page_data(page) + (at & (BIRTH_ENTRIES - 1u));
}

static uint64_t key_hash(purr_entity e) { return purr_hash_finish(purr_entity_hash(PURR_HASH_START, e)); }

static bool births_has_hashed(const struct purr_entity_index *m, uint64_t lineage, uint64_t hash)
{
    if (!m)
        return false;
    uint64_t at = hash & (m->capacity - 1u);
    for (uint64_t n = 0; n < m->capacity; n++, at = (at + 1u) & (m->capacity - 1u))
    {
        const birth_entry *p = births_at(m, at);
        const uint32_t state = p ? __atomic_load_n(&p->state, __ATOMIC_ACQUIRE) : 0u;
        if (!state)
            return false;
        if (state == 2u && __atomic_load_n(&p->lineage, __ATOMIC_RELAXED) == lineage)
            return true;
    }
    return false;
}

static bool births_has(const struct purr_entity_index *m, purr_entity key)
{
    return m && births_has_hashed(m, key.lineage, key_hash(key));
}

static void births_put_raw(struct purr_entity_index *m, uint64_t lineage, uint64_t hash, uint32_t slot)
{
    uint64_t at = hash & (m->capacity - 1u), tomb = UINT64_MAX;
    for (;;)
    {
        const birth_entry *p = births_at(m, at);
        const uint32_t state = p ? p->state : 0u;
        if (state == 2u && __atomic_load_n(&p->lineage, __ATOMIC_RELAXED) == lineage)
            return;
        if (state == 1u && tomb == UINT64_MAX)
            tomb = at;
        if (!state)
            break;
        at = (at + 1u) & (m->capacity - 1u);
    }
    if (tomb != UINT64_MAX)
    {
        at = tomb;
        m->tombs--;
    }
    birth_entry *p = births_change(m, at);
    __atomic_store_n(&p->lineage, lineage, __ATOMIC_RELAXED);
    __atomic_store_n(&p->slot, slot, __ATOMIC_RELAXED);
    __atomic_store_n(&p->state, 2u, __ATOMIC_RELEASE);
    m->count++;
    m->key_sum += hash;
}

static struct purr_entity_index *births_ensure(struct purr_entity_index **address, uint64_t clock)
{
    struct purr_entity_index *m = *address;
    if (m && m->count == UINT32_MAX)
        identity_failure("entity index capacity exhausted");
    if (!m || ((uint64_t)m->count + m->tombs + 1u) * 4u >= m->capacity * 3u)
    {
        // Tombstones require compaction, not growth proportional to lifetime churn.
        const bool grow = m && ((uint64_t)m->count + 1u) * 4u >= m->capacity * 3u;
        const uint64_t capacity = m ? m->capacity * (grow ? 2u : 1u) : BIRTH_ENTRIES;
        struct purr_entity_index *grown = index_new(capacity, BIRTH_PAGE_BYTES, BIRTH_SHIFT);
        for (uint64_t i = 0; m && i < m->capacity; i++)
        {
            const birth_entry *p = births_at(m, i);
            if (p && p->state == 2u)
                births_put_raw(grown, p->lineage, key_hash((purr_entity){clock, p->lineage}), p->slot);
        }
        grown->previous = m;
        __atomic_store_n(address, grown, __ATOMIC_RELEASE);
        m = grown;
    }
    return m;
}

static birth_entry *births_insert_unique_hashed(struct purr_entity_index **address, purr_entity key, uint64_t hash)
{
    struct purr_entity_index *m = births_ensure(address, key.birth);
    uint64_t at = hash & (m->capacity - 1u), tomb = UINT64_MAX;
    for (;;)
    {
        const birth_entry *p = births_at(m, at);
        const uint32_t state = p ? p->state : 0u;
        if (state == 2u && __atomic_load_n(&p->lineage, __ATOMIC_RELAXED) == key.lineage)
            return NULL;
        if (state == 1u && tomb == UINT64_MAX)
            tomb = at;
        if (!state)
            break;
        at = (at + 1u) & (m->capacity - 1u);
    }
    if (tomb != UINT64_MAX)
    {
        at = tomb;
        m->tombs--;
    }
    birth_entry *p = births_change(m, at);
    __atomic_store_n(&p->lineage, key.lineage, __ATOMIC_RELAXED);
    __atomic_store_n(&p->slot, UINT32_MAX, __ATOMIC_RELAXED);
    __atomic_store_n(&p->state, 2u, __ATOMIC_RELEASE);
    m->count++;
    m->key_sum += hash;
    return p;
}

static void births_put(struct purr_entity_index **address, purr_entity key)
{
    births_put_raw(births_ensure(address, key.birth), key.lineage, key_hash(key), UINT32_MAX);
}

static void births_remove(struct purr_entity_index *m, purr_entity key)
{
    if (!m)
        return;
    const uint64_t hash = key_hash(key);
    uint64_t at = hash & (m->capacity - 1u);
    for (uint64_t n = 0; n < m->capacity; n++, at = (at + 1u) & (m->capacity - 1u))
    {
        const birth_entry *p = births_at(m, at);
        if (!p || !p->state)
            return;
        if (p->state == 2u && __atomic_load_n(&p->lineage, __ATOMIC_RELAXED) == key.lineage)
        {
            birth_entry *w = births_change(m, at);
            __atomic_store_n(&w->state, 1u, __ATOMIC_RELEASE);
            m->count--;
            m->key_sum -= hash;
            m->tombs++;
            return;
        }
    }
}

static const purr_entity_slot *slot_of(const purr_entities *t, uint32_t index) { return purr_entity_slot_of(t, index); }

static bool slot_key(const purr_entity_slot *slot, purr_entity e)
{
    return __atomic_load_n(&slot->entity.birth, __ATOMIC_RELAXED) == e.birth &&
           __atomic_load_n(&slot->entity.lineage, __ATOMIC_RELAXED) == e.lineage;
}

// ---- The slots' index (struct purr_entity_index)

static uint64_t place_tag(const uint64_t hash) { return (hash | UINT64_C(2) << 32) >> 32 << 32; }

static uint64_t place_at(const struct purr_entity_index *m, const uint64_t at)
{
    const purr_page *p = __atomic_load_n(&m->page[at >> INDEX_SHIFT], __ATOMIC_ACQUIRE);
    return p ? __atomic_load_n((const uint64_t *)purr_page_data(p) + (at & (INDEX_ENTRIES - 1u)), __ATOMIC_ACQUIRE) : 0u;
}

static void place_write(struct purr_entity_index *m, const uint64_t at, const uint64_t place)
{
    const uint32_t p = (uint32_t)(at >> INDEX_SHIFT);
    purr_page *page = m->page[p];
    if (!page)
    {
        page = purr_page_new(PLACES_BYTES);
        __atomic_store_n(&m->page[p], page, __ATOMIC_RELEASE);
    }
    else if (purr_page_refs(page) != 1u)
    {
        page = purr_page_own_copy(page, 1, PLACES_BYTES);
        __atomic_store_n(&m->page[p], page, __ATOMIC_RELEASE);
    }
    __atomic_store_n((uint64_t *)purr_page_data(page) + (at & (INDEX_ENTRIES - 1u)), place, __ATOMIC_RELEASE);
}

static uint32_t places_get_hashed(const purr_entities *t, const purr_entity key, const uint64_t hash)
{
    const struct purr_entity_index *m = __atomic_load_n(&t->index, __ATOMIC_ACQUIRE);
    if (!m)
        return UINT32_MAX;
    const uint64_t tag = place_tag(hash);
    uint64_t at = hash & (m->capacity - 1u);
    for (uint64_t n = 0; n < m->capacity; n++, at = (at + 1u) & (m->capacity - 1u))
    {
        const uint64_t place = place_at(m, at);
        if (!place)
            return UINT32_MAX;
        if ((place ^ tag) >> 32 == 0u && slot_key(slot_of(t, (uint32_t)place), key))
            return (uint32_t)place;
    }
    return UINT32_MAX;
}

static uint32_t places_get(const purr_entities *t, const purr_entity key) { return places_get_hashed(t, key, key_hash(key)); }

// (A key that isn't in the index: whoever puts one has looked)
static void places_put_raw(struct purr_entity_index *m, const uint32_t slot, const uint64_t hash)
{
    uint64_t at = hash & (m->capacity - 1u), place;
    while ((place = place_at(m, at)) != 0u && place != PLACE_TOMB)
        at = (at + 1u) & (m->capacity - 1u);
    m->tombs -= place == PLACE_TOMB;
    place_write(m, at, place_tag(hash) | slot);
    m->count++;
}

// The slot has its key by now, which is where a table made anew reads the others' from
static void places_put(purr_entities *t, const uint32_t slot, const uint64_t hash)
{
    struct purr_entity_index *m = t->index;
    if (m && m->count == UINT32_MAX)
        identity_failure("entity index capacity exhausted");
    if (!m || ((uint64_t)m->count + m->tombs + 1u) * 4u >= m->capacity * 3u)
    {
        // Tombstones require compaction, not growth proportional to lifetime churn.
        const bool grow = m && ((uint64_t)m->count + 1u) * 4u >= m->capacity * 3u;
        struct purr_entity_index *grown = index_new(m ? m->capacity * (grow ? 2u : 1u) : INDEX_ENTRIES, PLACES_BYTES, INDEX_SHIFT);
        for (uint64_t i = 0; m && i < m->capacity; i++)
        {
            const uint64_t place = place_at(m, i);
            if (place && place != PLACE_TOMB)
                places_put_raw(grown, (uint32_t)place, key_hash(slot_of(t, (uint32_t)place)->entity));
        }
        grown->previous = m;
        __atomic_store_n(&t->index, grown, __ATOMIC_RELEASE);
        m = grown;
    }
    places_put_raw(m, slot, hash);
}

// The entry of the key `e` that slot `slot` had
static void places_remove(purr_entities *t, const uint32_t slot, const purr_entity e)
{
    struct purr_entity_index *m = t->index;
    if (!m || purr_entity_is_null(e))
        return;
    const uint64_t hash = key_hash(e), was = place_tag(hash) | slot;
    uint64_t at = hash & (m->capacity - 1u);
    for (uint64_t n = 0; n < m->capacity; n++, at = (at + 1u) & (m->capacity - 1u))
    {
        const uint64_t place = place_at(m, at);
        if (!place)
            return;
        if (place != was)
            continue;
        if (place_at(m, (at + 1u) & (m->capacity - 1u)) == 0u)
        {
            place_write(m, at, 0u);
            m->count--;
        }
        else
        {
            place_write(m, at, PLACE_TOMB);
            m->count--;
            m->tombs++;
        }
        return;
    }
}

static uint32_t used_on(const purr_entities *t, uint32_t p)
{
    const uint32_t left = t->next_unused - (p << PURR_ENTITY_PAGE_SHIFT);
    return left < SLOTS ? left : SLOTS;
}

// A slot to write the snaps of: what's in an order, and where each of its entities is, stays as it was
static purr_entity_slot *slot_to_snap(purr_entities *t, uint32_t index)
{
    const uint32_t p = index >> PURR_ENTITY_PAGE_SHIFT;
    // (Written where its slot is, which is what a projection's check of the slots' snaps goes by: purr/page.h)
    purr_page *const orig = t->page[p];
    const uint32_t off = (index & (SLOTS - 1u)) * (uint32_t)sizeof(purr_entity_slot);
    purr_page *own = orig;
    if (purr_page_refs(orig) != 1u)
    {
        own = purr_page_own_copy(orig, 1, used_on(t, p) * (uint32_t)sizeof(purr_entity_slot));
        __atomic_store_n(&t->page[p], own, __ATOMIC_RELEASE);
    }
    const uint64_t lines = purr_page_lines(own->size, off, (uint32_t)sizeof(purr_entity_slot));
    const uint64_t w = __atomic_load_n(&own->written, __ATOMIC_RELAXED);
    if ((w & lines) != lines)
        __atomic_store_n(&own->written, w | lines, __ATOMIC_RELAXED);
    __atomic_store_n(&own->hashed, UINT32_MAX, __ATOMIC_RELAXED);
    return (purr_entity_slot *)purr_page_data(own) + (index & (SLOTS - 1u));
}

// A slot to write anything else of: its entity, its place, whether it's alive. Every one of those is counted, and
// the count is what the runs kept of an order's rows were made at (purr_entities_ordered_archetype_spans).
// All callers hold order_lock or run single-threaded during command apply, so a release store suffices.
static purr_entity_slot *slot_to_change(purr_entities *t, uint32_t index)
{
    __atomic_store_n(&t->moves, t->moves + 1u, __ATOMIC_RELEASE);
    t->orders_as = 0u;
    return slot_to_snap(t, index);
}

static void make_room(purr_entities *t, uint32_t pages)
{
    if (pages <= t->room)
        return;
    uint32_t room = t->room ? t->room : 4u;
    while (room < pages)
    {
        if (room > UINT32_MAX / 2u)
            purr_out_of_memory();
        room *= 2u;
    }
    if ((uint64_t)room + 1u > SIZE_MAX / sizeof(purr_page *))
        purr_out_of_memory();
    purr_page **base = purr_alloc_zeroed((size_t)room + 1u, sizeof *base), **grown = base + 1;
    if (t->page && t->pages)
        memcpy(grown, t->page, (size_t)t->pages * sizeof *grown);
    base[0] = t->page ? (purr_page *)(void *)(t->page - 1) : NULL;
    __atomic_store_n(&t->page, grown, __ATOMIC_RELEASE);
    t->room = room;
}

// What a grown table and its indexes left behind for a reader that was at them then
static void rooms_settle(purr_entities *t)
{
    if (t->page)
    {
        void *old = t->page[-1];
        while (old)
        {
            purr_page **base = old;
            old = base[0];
            free(base);
        }
        t->page[-1] = NULL;
    }
    index_settle(t->index);
    index_settle(t->births);
}

void purr_entities_settle(purr_entities *t)
{
    rooms_settle(t);
    if (!t->retired_order && !t->retired_spans && !t->order_log)
        return;
    order_lock(t);
    retired_free(t->retired_order);
    t->retired_order = NULL;
    retired_runs_free(t->retired_spans);
    t->retired_spans = NULL;
    struct purr_entity_order_log *log = t->order_log;
    if (log)
    {
        // The changes every order has taken in go. An order that lacks some and wasn't asked for in a while goes
        // itself, so that it doesn't keep them: it's made from the slots if it's asked for again
        const uint64_t end = log->first + log->count;
        uint64_t least = end;
        bool dropped_order = false;
        if (log->count)
            t->orders_as = 0u;
        if (t->ordered && log->full_at != end)
        {
            if (log->full_at < log->first || ++log->full_idle > ORDER_IDLE_MOST)
            {
                order_release(t->ordered);
                t->ordered = NULL;
                dropped_order = true;
            }
            else
                least = log->full_at;
        }
        for (struct purr_entity_filtered_order *f = t->filtered_order; f; f = f->next)
        {
            if (!f->order || f->at == end)
                continue;
            if (f->at < log->first || ++f->idle > ORDER_IDLE_MOST)
            {
                order_release(f->order);
                f->order = NULL;
                dropped_order = true;
            }
            else if (f->at < least)
                least = f->at;
        }
        if (dropped_order)
            order_watch_refresh(t);
        const uint32_t taken = (uint32_t)(least - log->first);
        if (taken)
        {
            log->count -= taken;
            if (log->count)
                memmove(log->entries, log->entries + taken, (size_t)log->count * sizeof *log->entries);
            log->first = least;
        }
    }
    order_unlock(t);
}

// Where this thread last found each entity, in whichever table: a slot for
// each of SLOT_GUESSES places a key's own bits pick (its lineage is a hash
// already). Code that goes through a table's rows asks for the same entity
// again and again: its value, its place in last tick's world, whose
// slots are this one's, and all of it the next frame. A slot that's alive and
// holds the key is the entity's, in any table, so the guess is looked at
// before the key is hashed and looked up, and never trusted: a wrong one (two
// keys in one place, a slot that changed hands) costs a read. Nothing here is
// about where rows are, or the order entities were made in.
// Made the first time a thread looks one up; without the memory, no guesses.
#define SLOT_GUESSES 65536u
static PURR_THREAD_LOCAL uint32_t *slot_guesses;
#define SLOT_GUESSES_FAILED ((uint32_t *)(uintptr_t)1)

static uint32_t *slot_guess(const purr_entities *t, const purr_entity e)
{
    uint32_t *g = slot_guesses;
    if (__builtin_expect(!g, 0))
    {
        g = calloc(SLOT_GUESSES, sizeof *g); // The thread's, for as long as it lives
        slot_guesses = g ? g : SLOT_GUESSES_FAILED;
        if (!g)
            return NULL;
    }
    else if (__builtin_expect(g == SLOT_GUESSES_FAILED, 0))
        return NULL;
    // As many of them as four times the places in the table's index, which is up to a dozen for each entity: all of
    // them for a small table's entities were 256 KiB, where an entity just made is a wait for memory
    const struct purr_entity_index *m = __atomic_load_n(&t->index, __ATOMIC_ACQUIRE);
    const uint64_t most = m && m->capacity < SLOT_GUESSES / 4u ? 4u * m->capacity : SLOT_GUESSES;
    const uint64_t mixed = e.lineage ^ (e.lineage >> 29) ^ ((uint64_t)e.birth * UINT64_C(0x9E3779B97F4A7C15));
    return &g[(mixed ^ (mixed >> 16)) & (most - 1u)];
}

// (The key comes as its halves, and stays in registers to here: purr/entity.h)
uint32_t purr_entity_slot_index_key(const purr_entities *t, const uint64_t birth, const uint64_t lineage)
{
    const purr_entity e = {birth, lineage};
    if (purr_entity_is_null(e))
        return UINT32_MAX;
    uint32_t *const kept = slot_guess(t, e);
    if (kept)
    {
        const purr_entity_slot *guess = slot_of(t, *kept); // One the table hasn't got reads as free
        if (__atomic_load_n(&guess->state, __ATOMIC_ACQUIRE) == PURR_ENTITY_ALIVE && slot_key(guess, e))
            return *kept;
    }
    const uint32_t at = places_get(t, e);
    if (at == UINT32_MAX)
        return at;
    const purr_entity_slot *slot = slot_of(t, at);
    if (__atomic_load_n(&slot->state, __ATOMIC_ACQUIRE) != PURR_ENTITY_ALIVE || !slot_key(slot, e))
        return UINT32_MAX;
    if (kept)
        *kept = at;
    return at;
}

static uint32_t create_unchecked_slot(purr_entities *t, purr_entity key, uint64_t hash)
{
    uint32_t at;
    if (t->free_head)
        at = t->free_head - 1u;
    else
    {
        if (t->next_unused == UINT32_MAX)
            identity_failure("physical entity slot capacity exhausted");
        at = t->next_unused;
        if (!(at & (SLOTS - 1u)))
        {
            make_room(t, t->pages + 1u);
            t->page[t->pages++] = purr_page_new(PAGE_BYTES);
        }
        __atomic_store_n(&t->next_unused, at + 1u, __ATOMIC_RELEASE);
    }
    order_changed(t, key, at, ORDER_ABSENT, PURR_ARCHETYPE_NONE);
    purr_entity_slot *slot = slot_to_change(t, at);
    if (t->free_head)
    {
        t->free_head = slot->row;
        places_remove(t, at, slot->entity);
    }
    slot->archetype = PURR_ARCHETYPE_NONE;
    slot->row = 0;
    slot->snaps = 0;
    t->unplaced++;
    __atomic_store_n(&slot->entity.birth, key.birth, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->entity.lineage, key.lineage, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->state, PURR_ENTITY_ALIVE, __ATOMIC_RELEASE);
    places_put(t, at, hash);
    uint32_t *const kept = slot_guess(t, key); // It's asked for next: where it's put, and by its maker
    if (kept)
        *kept = at;
    return at;
}

static purr_entity create_unchecked(purr_entities *t, purr_entity key, uint64_t hash)
{
    (void)create_unchecked_slot(t, key, hash);
    return key;
}

static purr_entity create_key_locked(purr_entities *t, purr_entity key)
{
    if (!key.birth)
        identity_failure("keyed match entities need a nonzero identity clock");
    if (key.birth < t->key_clock)
        identity_failure("entity identity clock moved backwards");
    if (key.birth != t->key_clock)
    {
        // (A row that asks whether a key of this clock was given to the table reads the births once it sees the clock:
        // purr_entity_unregistered_key). Reuse a small (1-2 page, 1-2 KiB) births registry in place to avoid per-tick
        // malloc/free.
        struct purr_entity_index *b = t->births;
        if (b && !b->previous && b->page_shift == BIRTH_SHIFT && b->capacity <= 2u * BIRTH_ENTRIES)
        {
            const uint32_t pages = index_pages(b);
            for (uint32_t pi = 0; pi < pages; pi++)
            {
                purr_page *p = b->page[pi];
                if (!p)
                    continue;
                if (purr_page_refs(p) == 1u)
                {
                    memset(purr_page_data(p), 0, BIRTH_PAGE_BYTES);
                }
                else
                {
                    purr_page_release(p, 1);
                    __atomic_store_n(&b->page[pi], purr_page_new(BIRTH_PAGE_BYTES), __ATOMIC_RELEASE);
                }
            }
            b->count = 0;
            b->tombs = 0;
            b->key_sum = 0;
        }
        else
        {
            index_free(b);
            __atomic_store_n(&t->births, NULL, __ATOMIC_RELAXED);
        }
        __atomic_store_n(&t->key_clock, key.birth, __ATOMIC_RELEASE);
    }
    const uint64_t hash = key_hash(key);
    birth_entry *entry = NULL;
    if ((key.birth <= t->external_birth && places_get_hashed(t, key, hash) != UINT32_MAX) ||
        !(entry = births_insert_unique_hashed(&t->births, key, hash)))
        identity_failure("duplicate or colliding causal entity key; identities are never probed or reused");
    const uint32_t at = create_unchecked_slot(t, key, hash);
    __atomic_store_n(&entry->slot, at, __ATOMIC_RELAXED);
    return key;
}

purr_entity purr_entity_create_key(purr_entities *t, purr_entity key)
{
    order_lock(t);
    const purr_entity result = create_key_locked(t, key);
    order_unlock(t);
    return result;
}

void purr_entity_create_keys(purr_entities *t, const purr_entity *keys, const uint32_t count)
{
    if (!count)
        return;
    order_lock(t);
    for (uint32_t i = 0; i < count; i++)
        (void)create_key_locked(t, keys[i]);
    order_unlock(t);
}

// Whether a key was never given to the table: of a clock the table made nothing at yet, or not among that clock's
// births. Other threads may be giving it other keys (settle_system): a key whose maker the asking row waited for is
// among the births by then, and any other is one of the row's own system, which gives its keys once all its rows are
// done.
bool purr_entity_unregistered_key(const purr_entities *t, const uint64_t birth, const uint64_t lineage)
{
    if (__atomic_load_n(&t->key_clock, __ATOMIC_ACQUIRE) != birth)
        return true;
    const struct purr_entity_index *b = __atomic_load_n(&t->births, __ATOMIC_ACQUIRE);
    return !b || !births_has_hashed(b, lineage, key_hash((purr_entity){birth, lineage}));
}

purr_entity purr_entity_create(purr_entities *t)
{
    order_lock(t);
    if (t->unkeyed_next == UINT64_MAX)
        identity_failure("unkeyed entity namespace exhausted");
    const purr_entity key = {0, ++t->unkeyed_next};
    const uint64_t hash = key_hash(key);
    if (places_get_hashed(t, key, hash) != UINT32_MAX)
        identity_failure("unkeyed entity identity already installed");
    const purr_entity result = create_unchecked(t, key, hash);
    order_unlock(t);
    return result;
}

static bool destroy_at_slot(purr_entities *t, purr_entity e, const uint32_t at)
{
    if (at == UINT32_MAX)
        return false;
    purr_entity_slot *slot = slot_to_change(t, at);
    if (slot->archetype == PURR_ARCHETYPE_NONE)
        t->unplaced--;
    arch_moved(t, slot->archetype, t->moves);
    order_changed(t, e, at, slot->archetype, ORDER_ABSENT);
    __atomic_store_n(&slot->state, PURR_ENTITY_FREE, __ATOMIC_RELEASE);
    slot->archetype = PURR_ARCHETYPE_NONE;
    slot->row = t->free_head;
    slot->snaps = 0;
    t->free_head = at + 1u;
    if (t->gone_watch) purr_entities_gone_note(t, e);
    return true;
}

bool purr_entity_destroy(purr_entities *t, purr_entity e)
{
    order_lock(t);
    const bool ok = destroy_at_slot(t, e, purr_entity_slot_index(t, e));
    order_unlock(t);
    return ok;
}

static bool destroy_hinted_unlocked(purr_entities *t, purr_entity e, const uint32_t hint)
{
    uint32_t at = UINT32_MAX;
    if (hint < t->next_unused)
    {
        const purr_entity_slot *s = slot_of(t, hint);
        if (s->state == PURR_ENTITY_ALIVE && slot_key(s, e))
            at = hint;
    }
    if (at == UINT32_MAX)
        at = purr_entity_slot_index(t, e);
    return destroy_at_slot(t, e, at);
}

bool purr_entity_destroy_hinted(purr_entities *t, purr_entity e, const uint32_t hint)
{
    order_lock(t);
    const bool ok = destroy_hinted_unlocked(t, e, hint);
    order_unlock(t);
    return ok;
}

bool purr_entity_destroy_hinted_direct(purr_entities *t, purr_entity e, const uint32_t hint)
{
    return destroy_hinted_unlocked(t, e, hint);
}

// More entities gone than this between two clears and the list says so instead (gone_watch 2)
#define GONE_MOST 65536u

void purr_entities_watch_gone(purr_entities *t)
{
    if (!t->gone_watch) t->gone_watch = 1u;
}

const purr_entity *purr_entities_gone(const purr_entities *t, uint32_t *count, bool *lost)
{
    *count = t->gone_count;
    *lost = t->gone_watch != 1u;
    return t->gone;
}

void purr_entities_gone_note(purr_entities *t, const purr_entity e)
{
    if (t->gone_watch != 1u) return;
    if (t->gone_count == GONE_MOST) {
        t->gone_watch = 2u;
        return;
    }
    if (t->gone_count == t->gone_room) {
        const uint32_t room = t->gone_room ? t->gone_room * 2u : 16u;
        t->gone = purr_realloc(t->gone, (size_t)t->gone_room * sizeof *t->gone, (size_t)room * sizeof *t->gone);
        t->gone_room = room;
    }
    t->gone[t->gone_count++] = e;
}

void purr_entities_gone_clear(purr_entities *t)
{
    t->gone_count = 0;
    if (t->gone_watch) t->gone_watch = 1u;
}

uint64_t purr_entities_slot_page_hash(const purr_entities *t, const uint32_t page)
{
    if (page >= t->pages || !t->page[page]) return 0u;
    return purr_page_hash(t->page[page], used_on(t, page) * (uint32_t)sizeof(purr_entity_slot));
}

uint32_t purr_entities_owned_twice(const purr_entities *const *tables, const void *const *worlds, const uint32_t count,
                                   bool (*owns)(const void *world, purr_location at), purr_entity **found)
{
    *found = NULL;
    uint64_t slots = 0;
    for (uint32_t k = 0; k < count; k++)
        slots += tables[k]->next_unused;
    if (count < 2u || !slots)
        return 0;
    // A bit for each key, of which a few entities share one: only one whose bit is set already is looked for
    uint32_t log = 10u;
    while (UINT64_C(1) << log < slots * 16u)
        log++;
    const size_t bytes = (size_t)(UINT64_C(1) << (log - 3u));
    uint64_t *const bits = purr_scratch_memory(bytes);
    memset(bits, 0, bytes);
    uint32_t n = 0, room = 0;
    for (uint32_t k = 0; k < count; k++)
    {
        const purr_entities *const t = tables[k];
        for (uint32_t first = 0; first < t->next_unused; first += SLOTS)
        {
            if (!t->page[first / SLOTS])
                continue;
            const purr_entity_slot *const slot = slot_of(t, first);
            const uint32_t left = t->next_unused - first, here = left < SLOTS ? left : SLOTS;
            for (uint32_t i = 0; i < here; i++)
            {
                if (slot[i].state != PURR_ENTITY_ALIVE)
                    continue;
                const purr_entity e = slot[i].entity;
                const uint64_t at = (e.lineage ^ e.birth * UINT64_C(0x9E3779B97F4A7C15)) * UINT64_C(0xD6E8FEB86659FD93) >> (64u - log);
                const uint64_t bit = UINT64_C(1) << (at & 63u), had = bits[at >> 6];
                bits[at >> 6] = had | bit;
                if (!(had & bit) || !owns(worlds[k], (purr_location){slot[i].archetype, slot[i].row}))
                    continue;
                uint32_t before = 0; // Of the tables before this one
                for (uint32_t j = 0; j < k; j++)
                {
                    const uint32_t there = places_get(tables[j], e);
                    const purr_entity_slot *const other = there == UINT32_MAX ? NULL : slot_of(tables[j], there);
                    before += other && other->state == PURR_ENTITY_ALIVE && owns(worlds[j], (purr_location){other->archetype, other->row});
                }
                if (before != 1u) // (One that two had already is there)
                    continue;
                if (n == room)
                {
                    purr_entity *const more = purr_scratch_memory((size_t)(room = room ? room * 2u : 32u) * sizeof *more);
                    if (n)
                        memcpy(more, *found, n * sizeof *more);
                    *found = more;
                }
                (*found)[n++] = e;
            }
        }
    }
    return n;
}

bool purr_entities_page_shared(const purr_entities *a, const purr_entities *b, const uint32_t page)
{
    if (page >= a->pages || page >= b->pages || !a->page[page]) return false;
    return a->page[page] == b->page[page];
}

bool purr_entity_erase(purr_entities *t, purr_entity e)
{
    if (purr_entity_is_null(e))
        return false;
    order_lock(t);
    const uint32_t at = places_get(t, e);
    if (at == UINT32_MAX || slot_of(t, at)->state == PURR_ENTITY_AWAY)
    {
        order_unlock(t);
        return false;
    }
    purr_entity_slot *slot = slot_to_change(t, at);
    if (slot->state == PURR_ENTITY_FREE)
    {
        // Destroyed here, its slot among the free ones already: only what says so goes
        places_remove(t, at, e);
        __atomic_store_n(&slot->entity.birth, 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&slot->entity.lineage, 0u, __ATOMIC_RELAXED);
        order_unlock(t);
        return true;
    }
    if (slot->archetype == PURR_ARCHETYPE_NONE)
        t->unplaced--;
    arch_moved(t, slot->archetype, t->moves);
    order_changed(t, e, at, slot->archetype, ORDER_ABSENT);
    __atomic_store_n(&slot->state, PURR_ENTITY_FREE, __ATOMIC_RELEASE);
    if (t->gone_watch) purr_entities_gone_note(t, e);
    // No key stays in the slot or the index: nothing says it was here, and it can be installed again
    places_remove(t, at, e);
    __atomic_store_n(&slot->entity.birth, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->entity.lineage, 0u, __ATOMIC_RELAXED);
    slot->archetype = PURR_ARCHETYPE_NONE;
    slot->row = t->free_head;
    slot->snaps = 0;
    t->free_head = at + 1u;
    order_unlock(t);
    return true;
}

bool purr_entity_install(purr_entities *t, purr_entity e)
{
    if (purr_entity_is_null(e))
        return false;
    order_lock(t);
    const uint64_t hash = key_hash(e);
    const uint32_t at = places_get_hashed(t, e, hash);
    if (at != UINT32_MAX)
    {
        const purr_entity_slot *had = slot_of(t, at);
        if (had->state != PURR_ENTITY_AWAY || !slot_key(had, e))
        {
            order_unlock(t);
            return false;
        }
        order_changed(t, e, at, ORDER_ABSENT, PURR_ARCHETYPE_NONE);
        purr_entity_slot *slot = slot_to_change(t, at);
        slot->archetype = PURR_ARCHETYPE_NONE;
        slot->row = 0;
        slot->snaps = 0;
        slot->state = PURR_ENTITY_ALIVE;
        t->unplaced++;
        if (e.birth > t->external_birth)
            t->external_birth = e.birth;
        order_unlock(t);
        return true;
    }
    create_unchecked(t, e, hash);
    if (e.birth > t->external_birth)
        t->external_birth = e.birth;
    order_unlock(t);
    return true;
}

void purr_entity_forget(purr_entities *t, purr_entity e, bool away)
{
    if (!away)
    {
        (void)purr_entity_destroy(t, e);
        return;
    }
    order_lock(t);
    const uint32_t at = purr_entity_slot_index(t, e);
    if (at != UINT32_MAX)
    {
        purr_entity_slot *slot = slot_to_change(t, at);
        if (slot->archetype == PURR_ARCHETYPE_NONE)
            t->unplaced--;
        arch_moved(t, slot->archetype, t->moves);
        order_changed(t, e, at, slot->archetype, ORDER_ABSENT);
        slot->state = PURR_ENTITY_AWAY;
        slot->archetype = PURR_ARCHETYPE_AWAY;
        slot->row = 0;
        slot->snaps = 0;
        if (t->gone_watch) purr_entities_gone_note(t, e);
    }
    order_unlock(t);
}

bool purr_entity_release(purr_entities *t, purr_entity e)
{
    order_lock(t);
    const uint32_t at = places_get(t, e);
    if (at == UINT32_MAX || slot_of(t, at)->state != PURR_ENTITY_AWAY)
    {
        order_unlock(t);
        return false;
    }
    purr_entity_slot *slot = slot_to_change(t, at);
    slot->state = PURR_ENTITY_FREE;
    slot->archetype = PURR_ARCHETYPE_NONE;
    slot->row = t->free_head;
    slot->snaps = 0;
    t->free_head = at + 1u;
    order_unlock(t);
    return true;
}

bool purr_entity_died_here(const purr_entities *t, purr_entity e)
{
    if (purr_entity_is_null(e))
        return false;
    const uint32_t at = places_get(t, e);
    return at != UINT32_MAX && slot_of(t, at)->state == PURR_ENTITY_FREE;
}

static void entity_place(purr_entities *t, const purr_entity e, const purr_location loc)
{
    const uint32_t at = purr_entity_slot_index(t, e);
    if (at != UINT32_MAX)
    {
        purr_entity_slot *slot = slot_to_change(t, at);
        const bool was_unplaced = slot->archetype == PURR_ARCHETYPE_NONE;
        const bool now_unplaced = loc.archetype == PURR_ARCHETYPE_NONE;
        if (was_unplaced != now_unplaced)
            t->unplaced += now_unplaced ? 1u : (uint32_t)-1;
        arch_moved(t, slot->archetype, t->moves);
        arch_moved(t, loc.archetype, t->moves);
        order_changed(t, e, at, slot->archetype, loc.archetype);
        slot->archetype = loc.archetype;
        slot->row = loc.row;
    }
}

void purr_entity_set_location(purr_entities *t, const purr_entity e, const purr_location loc)
{
    order_lock(t);
    entity_place(t, e, loc);
    order_unlock(t);
}

void purr_entity_set_location_direct(purr_entities *t, const purr_entity e, const purr_location loc)
{
    entity_place(t, e, loc);
}

purr_location purr_entity_location_key(const purr_entities *t, const uint64_t birth, const uint64_t lineage)
{
    const uint32_t at = purr_entity_slot_index_key(t, birth, lineage);
    if (at == UINT32_MAX)
        return (purr_location){PURR_ARCHETYPE_NONE, 0};
    const purr_entity_slot *slot = slot_of(t, at);
    return (purr_location){slot->archetype, slot->row};
}

purr_entity purr_entity_in_slot(const purr_entities *t, uint32_t at)
{
    if (at >= t->next_unused)
        return (purr_entity){0};
    const purr_entity_slot *slot = slot_of(t, at);
    return slot->state == PURR_ENTITY_ALIVE ? slot->entity : (purr_entity){0};
}

void purr_entity_snap(purr_entities *t, purr_entity e)
{
    const uint32_t at = purr_entity_slot_index(t, e);
    if (at != UINT32_MAX)
    {
        slot_to_snap(t, at)->snaps++;
        t->correction_marks = 1u;
    }
}
void purr_entity_set_snaps(purr_entities *t, purr_entity e, uint32_t snaps)
{
    const uint32_t at = purr_entity_slot_index(t, e);
    if (at != UINT32_MAX && slot_of(t, at)->snaps != snaps)
    {
        slot_to_snap(t, at)->snaps = snaps;
        if (snaps)
            t->correction_marks = 1u;
    }
}
uint32_t purr_entity_snaps(const purr_entities *t, purr_entity e)
{
    if (!t->correction_marks)
        return 0u;
    const uint32_t at = purr_entity_slot_index(t, e);
    return at == UINT32_MAX ? 0 : slot_of(t, at)->snaps;
}

static uint64_t orders_numbered; // purr_entities.orders_as: how many there were

// `to`'s orders, runs of rows and changes they have yet to take in become `source`'s. Under the source's order lock.
static void orders_copy(purr_entities *to, const purr_entities *source)
{
    struct purr_entity_filtered_order *reuse = to->filtered_order;
    to->filtered_order = NULL;
    to->orders_as = source->orders_as;
    // The ones that have yet to take in changes made since are copied with those changes, where they're few
    // (ORDER_COPY_MOST): the copy takes them in as its source would. A copy of a table nothing settles (a world
    // kept and changed, never ticked) copies no more than that of them.
    const struct purr_entity_order_log *had = source->order_log;
    const uint64_t end = order_log_end(source);
    uint64_t least = end;
    if (had)
    {
        if (source->ordered && had->full_at >= had->first)
            least = had->full_at;
        for (const struct purr_entity_filtered_order *f = source->filtered_order; f; f = f->next)
        {
            if (f->order && f->at >= had->first && f->at < least)
                least = f->at;
        }
        if (end - least > ORDER_COPY_MOST)
        {
            least = end;
            to->orders_as = 0u; // It has fewer
        }
        struct purr_entity_order_log *log = to->order_log;
        if (!log)
            log = to->order_log = purr_alloc_zeroed(1, sizeof *log);
        log->first = least;
        log->full_at = had->full_at;
        log->full_idle = had->full_idle;
        const uint32_t count = (uint32_t)(end - least);
        if (count > log->room)
        {
            free(log->entries);
            log->entries = purr_alloc((size_t)count * sizeof *log->entries);
            log->room = count;
        }
        if (count)
            memcpy(log->entries, had->entries + (had->count - count), (size_t)count * sizeof *log->entries);
        log->count = count;
    }
    else
    {
        order_log_free(to);
    }
    struct purr_entity_order *const want_ordered = !had || had->full_at >= least ? source->ordered : NULL;
    if (to->ordered != want_ordered)
    {
        order_release(to->ordered);
        to->ordered = order_retain(want_ordered);
    }
    struct purr_entity_filtered_order **last = &to->filtered_order;
    for (const struct purr_entity_filtered_order *f = source->filtered_order; f; f = f->next)
    {
        if (!f->order || (had && f->at < least))
            continue;
        struct purr_entity_filtered_order *mine = NULL;
        if (reuse)
        {
            mine = reuse;
            reuse = reuse->next;
            if (mine->count != f->count)
            {
                order_release(mine->order);
                runs_release(mine->runs);
                free(mine);
                mine = NULL;
            }
        }
        if (!mine)
        {
            mine = purr_alloc(sizeof *mine + (size_t)f->count * sizeof *f->archetypes);
            mine->order = order_retain(f->order);
            mine->runs = runs_retain(f->runs);
        }
        else
        {
            if (mine->order != f->order)
            {
                order_release(mine->order);
                mine->order = order_retain(f->order);
            }
            if (mine->runs != f->runs)
            {
                runs_release(mine->runs);
                mine->runs = runs_retain(f->runs);
            }
        }
        mine->next = NULL;
        mine->at = f->at;
        mine->idle = f->idle;
        mine->count = f->count;
        // ...and where its entities' rows are, which the copy's slots say as the source's do: at the source's count
        // of writes, which is the copy's from here (below)
        mine->runs_at = f->runs_at;
        memcpy(mine->archetypes, f->archetypes, (size_t)f->count * sizeof *f->archetypes);
        *last = mine;
        last = &mine->next;
    }
    filtered_free(reuse);
    order_watch_refresh(to);
    to->moves = __atomic_load_n(&source->moves, __ATOMIC_ACQUIRE);
    to->arch_moves_high = source->arch_moves_high;
    if (source->arch_moves_count > to->arch_moves_count)
    {
        to->arch_moves = purr_realloc(to->arch_moves, (size_t)to->arch_moves_count * sizeof *to->arch_moves,
                                      (size_t)source->arch_moves_count * sizeof *to->arch_moves);
        to->arch_moves_count = source->arch_moves_count;
    }
    if (source->arch_moves_count)
        memcpy(to->arch_moves, source->arch_moves, (size_t)source->arch_moves_count * sizeof *to->arch_moves);
    if (to->arch_moves_count > source->arch_moves_count)
        memset(to->arch_moves + source->arch_moves_count, 0,
               (size_t)(to->arch_moves_count - source->arch_moves_count) * sizeof *to->arch_moves);
}

#ifdef PURR_HEAP_CHECKS
// Two tables that say they have the same orders do. (A copy leaves out a subset whose order its source let go of)
static const struct purr_entity_filtered_order *with_order(const struct purr_entity_filtered_order *f)
{
    while (f && !f->order)
        f = f->next;
    return f;
}
static void orders_check(const purr_entities *a, const purr_entities *b)
{
    const struct purr_entity_filtered_order *f = with_order(a->filtered_order), *g = with_order(b->filtered_order);
    while (f && g && f->order == g->order && f->runs == g->runs && f->runs_at == g->runs_at && f->at == g->at && f->idle == g->idle
           && f->count == g->count && !memcmp(f->archetypes, g->archetypes, (size_t)f->count * sizeof *f->archetypes))
    {
        f = with_order(f->next);
        g = with_order(g->next);
    }
    const char *const differs = f || g ? "a subset" : a->ordered != b->ordered ? "the order of all" : order_log_end(a) != order_log_end(b) ? "the changes since"
                                : a->moves != b->moves || a->arch_moves_high != b->arch_moves_high ? "the count of writes" : NULL;
    if (!differs)
        return;
    fprintf(stderr, "purr: two tables of entities say they have the same orders, and differ in %s (PURR_HEAP_CHECKS)\n", differs);
    abort();
}
#endif

void purr_entities_copy(purr_entities *to, const purr_entities *from)
{
    if (to == from)
        return;
    const uint32_t shared_pages = from->pages < to->pages ? from->pages : to->pages;
    for (uint32_t p = 0; p < shared_pages; p++)
    {
        if (to->page[p] != from->page[p])
        {
            purr_page_retain(from->page[p]);
            purr_page_release(to->page[p], 1);
        }
    }
    for (uint32_t p = shared_pages; p < from->pages; p++)
        purr_page_retain(from->page[p]);
    for (uint32_t p = shared_pages; p < to->pages; p++)
        purr_page_release(to->page[p], 1);
    retired_free(to->retired_order);
    to->retired_order = NULL;
    retired_runs_free(to->retired_spans);
    to->retired_spans = NULL;
    rooms_settle(to);
    // The orders made of `from` as it is are the copy's too: the same entities in the same slots. A world that's
    // copied each tick (a predicting client's, a server's kept ticks) would otherwise sort every entity it has
    // again for each system and query, each tick, though nothing came or went.
    purr_entities *source = (purr_entities *)from; // Its orders are derived: see purr_entities_ordered
    order_lock(source);
    if (!source->orders_as)
        source->orders_as = __atomic_add_fetch(&orders_numbered, UINT64_C(1), __ATOMIC_RELAXED);
    const bool same_orders = to->orders_as == source->orders_as; // (As a world that runs its last ticks again and again has)
    if (!same_orders)
        orders_copy(to, source);
#ifdef PURR_HEAP_CHECKS
    else
        orders_check(to, source);
#endif
    order_unlock(source);
    to->index = index_replace(to->index, from->index);
    to->births = index_replace(to->births, from->births);
    make_room(to, from->pages);
    if (from->pages)
        memcpy(to->page, from->page, (size_t)from->pages * sizeof *to->page);
    to->next_unused = from->next_unused;
    to->free_head = from->free_head;
    to->pages = from->pages;
    to->key_clock = from->key_clock;
    to->unkeyed_next = from->unkeyed_next;
    to->external_birth = from->external_birth;
    // The entities that went since they were last asked for: whoever asks the copy is told as the source would be
    if (from->gone_count > to->gone_room) {
        to->gone = purr_realloc(to->gone, (size_t)to->gone_room * sizeof *to->gone, (size_t)from->gone_count * sizeof *to->gone);
        to->gone_room = from->gone_count;
    }
    if (from->gone_count) memcpy(to->gone, from->gone, (size_t)from->gone_count * sizeof *to->gone);
    to->gone_count = from->gone_count;
    to->gone_watch = from->gone_watch;
    to->correction_marks = from->correction_marks;
    to->unplaced = from->unplaced;
}

uint64_t purr_entities_hash(uint64_t h, const purr_entities *t)
{
    h = purr_hash_more(h, &t->next_unused, sizeof t->next_unused);
    h = purr_hash_more(h, &t->free_head, sizeof t->free_head);
    h = purr_hash_more(h, &t->key_clock, sizeof t->key_clock);
    h = purr_hash_more(h, &t->unkeyed_next, sizeof t->unkeyed_next);
    const uint32_t count = t->births ? t->births->count : 0;
    const uint64_t born = t->births ? t->births->key_sum : 0;
    h = purr_hash_more(h, &count, sizeof count);
    h = purr_hash_more(h, &born, sizeof born);
    for (uint32_t p = 0; p < t->pages; p++)
    {
        const uint64_t page = purr_page_hash(t->page[p], used_on(t, p) * (uint32_t)sizeof(purr_entity_slot));
        h = purr_hash_more(h, &page, sizeof page);
    }
    return h;
}
void purr_entities_stale(const purr_entities *t, purr_stale_pages *s)
{
    for (uint32_t p = 0; p < t->pages; p++)
        purr_page_stale(s, t->page[p], used_on(t, p) * (uint32_t)sizeof(purr_entity_slot));
}
void purr_entities_free(purr_entities *t)
{
    for (uint32_t p = 0; t->page && p < t->room && p < t->pages; p++)
        purr_page_release(t->page[p], 1);
    purr_entities_settle(t);
    order_release(t->ordered);
    filtered_free(t->filtered_order);
    order_log_free(t);
    if (t->page)
        free(t->page - 1);
    index_free(t->index);
    index_free(t->births);
    free(t->arch_moves);
    free(t->gone);
    memset(t, 0, sizeof *t);
}

static bool rebuild_index(purr_entities *t)
{
    for (uint32_t at = 0; at < t->next_unused; at++)
    {
        const purr_entity_slot *s = slot_of(t, at);
        if (s->state > PURR_ENTITY_AWAY)
            return false;
        if (s->state == PURR_ENTITY_FREE)
        {
            if (s->archetype != PURR_ARCHETYPE_NONE || s->row > t->next_unused || s->snaps)
                return false;
            // A slot purr_entity_erase freed has no key at all: nothing of what was in it is known
            if (purr_entity_is_null(s->entity))
                continue;
            if (places_get(t, s->entity) != UINT32_MAX)
                return false;
            if (s->entity.birth > t->external_birth)
                t->external_birth = s->entity.birth;
            places_put(t, at, key_hash(s->entity));
            continue;
        }
        if (purr_entity_is_null(s->entity) || places_get(t, s->entity) != UINT32_MAX)
            return false;
        if (s->state == PURR_ENTITY_AWAY && (s->archetype != PURR_ARCHETYPE_AWAY || s->row || s->snaps))
            return false;
        if (s->state == PURR_ENTITY_ALIVE && s->archetype == PURR_ARCHETYPE_NONE)
            t->unplaced++;
        if (s->snaps)
            t->correction_marks = 1u;
        if (s->entity.birth > t->external_birth)
            t->external_birth = s->entity.birth;
        places_put(t, at, key_hash(s->entity));
    }
    uint32_t free = t->free_head, count = 0, expected = 0;
    for (uint32_t at = 0; at < t->next_unused; at++)
        expected += slot_of(t, at)->state == PURR_ENTITY_FREE;
    while (free)
    {
        if (free > t->next_unused || count++ >= expected)
            return false;
        const purr_entity_slot *s = slot_of(t, free - 1u);
        if (s->state != PURR_ENTITY_FREE)
            return false;
        free = s->row;
    }
    return count == expected;
}

static int entity_compare_qsort(const void *a, const void *b)
{
    return purr_entity_compare(*(const purr_entity *)a, *(const purr_entity *)b);
}
static purr_entity *birth_keys(const purr_entities *t, uint32_t *count)
{
    *count = t->births ? t->births->count : 0;
    if (!*count)
        return NULL;
    if ((uint64_t)*count * sizeof(purr_entity) > SIZE_MAX)
        purr_out_of_memory();
    purr_entity *keys = purr_alloc((size_t)*count * sizeof *keys);
    uint32_t n = 0;
    for (uint64_t i = 0; i < t->births->capacity; i++)
    {
        const birth_entry *p = births_at(t->births, i);
        if (p && p->state == 2u)
            keys[n++] = (purr_entity){t->key_clock, p->lineage};
    }
    qsort(keys, n, sizeof *keys, entity_compare_qsort);
    return keys;
}
uint32_t purr_entities_packed_size(const purr_entities *t)
{
    const uint64_t n =
        28u + (uint64_t)t->next_unused * sizeof(purr_entity_slot) + (uint64_t)(t->births ? t->births->count : 0) * 16u;
    if (n > UINT32_MAX)
        identity_failure("packed entity state exceeds the 4 GiB serialization bound");
    return (uint32_t)n;
}
void purr_entities_pack(const purr_entities *t, purr_writer *w)
{
    purr_write_u32(w, t->next_unused);
    purr_write_u32(w, t->free_head);
    purr_write_u64(w, t->key_clock);
    purr_write_u64(w, t->unkeyed_next);
    uint32_t count;
    purr_entity *keys = birth_keys(t, &count);
    purr_write_u32(w, count);
    for (uint32_t i = 0; i < count; i++)
    {
        purr_write_u64(w, keys[i].birth);
        purr_write_u64(w, keys[i].lineage);
    }
    free(keys);
    for (uint32_t p = 0; p < t->pages; p++)
        purr_write_bytes(w, purr_page_data(t->page[p]), used_on(t, p) * (uint32_t)sizeof(purr_entity_slot));
}
static bool read_births_after(purr_entities *t, purr_reader *r, uint32_t count, purr_entity *previous)
{
    if (count > (r->size - r->at) / 16u)
        return false;
    for (uint32_t i = 0; i < count; i++)
    {
        const uint64_t birth = purr_read_u64(r);
        const uint64_t lineage = purr_read_u64(r);
        purr_entity key = {birth, lineage};
        if (r->failed || !key.birth || key.birth != t->key_clock ||
            (!purr_entity_is_null(*previous) && purr_entity_compare(*previous, key) >= 0))
            return false;
        births_put(&t->births, key);
        *previous = key;
    }
    return !r->failed;
}
static bool read_births(purr_entities *t, purr_reader *r, uint32_t count)
{
    purr_entity previous = {0};
    return read_births_after(t, r, count, &previous);
}
bool purr_entities_unpack(purr_entities *t, purr_reader *r)
{
    purr_entities next = {0};
    next.next_unused = purr_read_u32(r);
    next.free_head = purr_read_u32(r);
    next.key_clock = purr_read_u64(r);
    next.unkeyed_next = purr_read_u64(r);
    const uint32_t count = purr_read_u32(r);
    bool ok = !r->failed && next.free_head <= next.next_unused && read_births(&next, r, count);
    ok = ok && next.next_unused <= (r->size - r->at) / sizeof(purr_entity_slot);
    if (ok)
    {
        next.pages = (uint32_t)(((uint64_t)next.next_unused + SLOTS - 1u) >> PURR_ENTITY_PAGE_SHIFT);
        make_room(&next, next.pages);
        for (uint32_t p = 0; ok && p < next.pages; p++)
        {
            const uint32_t n = used_on(&next, p) * (uint32_t)sizeof(purr_entity_slot);
            const uint8_t *bytes = purr_read_bytes(r, n);
            ok = bytes != NULL;
            if (ok)
            {
                next.page[p] = purr_page_new(PAGE_BYTES);
                memcpy(purr_page_data(next.page[p]), bytes, n);
            }
        }
        ok = ok && rebuild_index(&next);
    }
    if (!ok)
    {
        purr_entities_free(&next);
        return false;
    }
    purr_entities_settle(&next);
    purr_entities_free(t);
    *t = next;
    return true;
}

#define SLOT ((uint32_t)sizeof(purr_entity_slot))
#define BIRTH_KEYS 1024u
#define BIRTH_BYTES (BIRTH_KEYS * (uint32_t)sizeof(purr_entity))
static uint32_t birth_pages(uint32_t count) { return (uint32_t)(((uint64_t)count + BIRTH_KEYS - 1u) / BIRTH_KEYS); }
static uint32_t birth_used(uint32_t count, uint32_t page)
{
    if (page >= birth_pages(count)) return 0;
    const uint32_t first = page * BIRTH_KEYS;
    return count - first < BIRTH_KEYS ? count - first : BIRTH_KEYS;
}
void purr_entities_pack_delta(const purr_entities *t, const purr_entities *base, purr_delta_writer *d)
{
    purr_delta_number(d, t->next_unused);
    purr_delta_number(d, t->free_head);
    purr_delta_number64(d, t->key_clock);
    purr_delta_number64(d, t->unkeyed_next);
    uint32_t count;
    purr_entity *keys = birth_keys(t, &count);
    purr_delta_number(d, count);
    uint32_t removed_count = 0, added_count = 0;
    const uint32_t base_count = base && base->births ? base->births->count : 0;
    const bool shared_clock = d->xor && base && base->key_clock == t->key_clock;
    purr_entity *removed = NULL;
    if (shared_clock)
    {
        if ((uint64_t)base_count * sizeof *removed > SIZE_MAX)
            purr_out_of_memory();
        if (base_count)
            removed = purr_alloc((size_t)base_count * sizeof *removed);
        for (uint64_t i = 0; base->births && i < base->births->capacity; i++)
        {
            const birth_entry *entry = births_at(base->births, i);
            if (entry && entry->state == 2u)
            {
                const purr_entity key = {base->key_clock, entry->lineage};
                if (!births_has(t->births, key))
                    removed[removed_count++] = key;
            }
        }
        for (uint32_t i = 0; i < count; i++)
            added_count += !births_has(base->births, keys[i]);
    }
    // A clock-local registry is a set, not an ordered byte stream. Inserting
    // one key must not resend the sorted tail of thousands of stable keys.
    const bool edits = shared_clock && ((uint64_t)removed_count + added_count) * 8u + 10u < (uint64_t)count * 16u;
    purr_delta_number(d, d->by_need ? 2u : edits ? 1u : 0u);
    if (d->by_need)
    {
        for (uint32_t p = 0; p < birth_pages(count); p++)
            purr_delta_region(d, keys + (size_t)p * BIRTH_KEYS, birth_used(count, p) * 16u, NULL, 0, false, 16u);
    }
    else if (edits)
    {
        if (removed_count > 1u)
            qsort(removed, removed_count, sizeof *removed, entity_compare_qsort);
        purr_delta_number(d, removed_count);
        purr_delta_number(d, added_count);
        for (uint32_t i = 0; i < removed_count; i++)
            purr_write_u64(&d->bytes, removed[i].lineage);
        for (uint32_t i = 0; i < count; i++)
            if (!births_has(base->births, keys[i]))
                purr_write_u64(&d->bytes, keys[i].lineage);
    }
    else
        for (uint32_t i = 0; i < count; i++)
        {
            purr_write_u64(&d->bytes, keys[i].birth);
            purr_write_u64(&d->bytes, keys[i].lineage);
        }
    free(removed);
    free(keys);
    purr_delta_close(d);
    for (uint32_t p = 0; p < t->pages; p++)
    {
        const purr_page *b = base && p < base->pages ? base->page[p] : NULL;
        purr_delta_region(d, purr_page_data(t->page[p]), used_on(t, p) * SLOT, b ? purr_page_data(b) : NULL,
                          b ? used_on(base, p) * SLOT : 0u, b == t->page[p], SLOT);
    }
    purr_delta_close(d);
}
bool purr_entities_unpack_delta(purr_entities *t, const purr_entities *base, purr_delta_reader *d)
{
    purr_entities next = {0};
    next.next_unused = purr_delta_get_number(d);
    next.free_head = purr_delta_get_number(d);
    next.key_clock = purr_delta_get_number64(d);
    next.unkeyed_next = purr_delta_get_number64(d);
    const uint32_t count = purr_delta_get_number(d);
    const uint32_t registry_mode = purr_delta_get_number(d);
    bool ok = !d->bytes.failed && next.free_head <= next.next_unused;
    if (ok && registry_mode == 0u)
        ok = read_births(&next, &d->bytes, count);
    else if (ok && registry_mode == 1u)
    {
        const uint32_t removed = purr_delta_get_number(d);
        const uint32_t added = purr_delta_get_number(d);
        const uint32_t base_count = base && base->births ? base->births->count : 0;
        ok = !d->bytes.failed && d->xor && base && base->key_clock == next.key_clock && next.key_clock &&
             removed <= base_count && (uint64_t)base_count - removed + added == count &&
             (uint64_t)removed + added <= (d->bytes.size - d->bytes.at) / 8u;
        if (ok)
            next.births = index_copy(base->births);
        uint64_t previous = 0;
        for (uint32_t i = 0; ok && i < removed; i++)
        {
            const uint64_t lineage = purr_read_u64(&d->bytes);
            const purr_entity key = {next.key_clock, lineage};
            ok = !d->bytes.failed && (!i || lineage > previous) && births_has(next.births, key);
            if (ok)
                births_remove(next.births, key);
            previous = lineage;
        }
        previous = 0;
        for (uint32_t i = 0; ok && i < added; i++)
        {
            const uint64_t lineage = purr_read_u64(&d->bytes);
            const purr_entity key = {next.key_clock, lineage};
            ok = !d->bytes.failed && (!i || lineage > previous) && !births_has(base->births, key);
            if (ok)
                births_put(&next.births, key);
            previous = lineage;
        }
    }
    else if (ok && registry_mode == 2u)
    {
        uint32_t base_count = 0;
        purr_entity *base_keys = base ? birth_keys(base, &base_count) : NULL;
        const uint32_t pages = birth_pages(count);
        ok = !d->xor && pages <= (uint64_t)birth_pages(base_count) + (d->bytes.size - d->bytes.at);
        ok = ok && purr_budget_take((uint64_t)count * sizeof(birth_entry) * 4u); // Its set is half empty, and grew to that
        uint8_t *scratch = ok && pages ? purr_alloc(BIRTH_BYTES) : NULL;
        purr_entity previous = {0};
        for (uint32_t p = 0; ok && p < pages; p++)
        {
            const uint32_t n = birth_used(count, p), was = birth_used(base_count, p);
            const purr_entity *before = was ? base_keys + (size_t)p * BIRTH_KEYS : NULL;
            memset(scratch, 0, n * 16u);
            ok = purr_delta_get(d, scratch, n * 16u, before, was * 16u);
            purr_reader region = {scratch, n * 16u, 0, false};
            ok = ok && read_births_after(&next, &region, n, &previous);
        }
        free(scratch);
        free(base_keys);
    }
    else
        ok = false;
    ok = ok && purr_delta_closed(d);
    next.pages = (uint32_t)(((uint64_t)next.next_unused + SLOTS - 1u) >> PURR_ENTITY_PAGE_SHIFT);
    ok = ok && next.pages <= (uint64_t)(base ? base->pages : 0u) + (d->bytes.size - d->bytes.at);
    ok = ok && purr_budget_take((uint64_t)next.pages * (PAGE_BYTES / 2u)); // Its index, made again whatever is shared
    if (ok)
    {
        make_room(&next, next.pages);
        for (uint32_t p = 0; ok && p < next.pages; p++)
        {
            purr_page *b = base && p < base->pages ? base->page[p] : NULL;
            next.page[p] =
                purr_delta_page(d, used_on(&next, p) * SLOT, PAGE_BYTES, 1, b, b ? used_on(base, p) * SLOT : 0u, true);
            ok = next.page[p] != NULL;
        }
        ok = ok && purr_delta_closed(d) && rebuild_index(&next);
    }
    if (!ok)
    {
        purr_entities_free(&next);
        return false;
    }
    purr_entities_settle(&next);
    purr_entities_free(t);
    *t = next;
    return true;
}

// Whether slot `s` of a page of `t` holds an entity `base`'s page doesn't account for (purr/entity.h)
static bool slot_placed(const purr_entity_slot *now, const purr_entity_slot *was, const uint32_t s, const uint32_t had,
                        const uint64_t *apart, const uint32_t archetypes, const uint64_t since)
{
    const uint32_t in = now[s].archetype;
    if (now[s].state != PURR_ENTITY_ALIVE || in >= archetypes || now[s].entity.birth > since)
        return false; // No location of it is read (gone, away, or waiting for its tick's end), or it isn't asked about
    if (s >= had || was[s].state != PURR_ENTITY_ALIVE || !purr_entity_equal(was[s].entity, now[s].entity))
        return true;
    const uint32_t from = was[s].archetype;
    if (from == in)
        return false;
    if (!apart || from >= archetypes)
        return true;
    return (apart[(size_t)from * ((archetypes + 63u) / 64u) + (in >> 6)] >> (in & 63u) & 1u) != 0;
}

bool purr_entities_placed_since(const purr_entities *t, const purr_entities *base, const uint64_t *apart,
                                const uint32_t archetypes, const uint64_t since, const uint32_t most, purr_placed *out)
{
    *out = (purr_placed){0};
    // Counted, then put: the set is made once, at no more than half full
    for (int pass = 0; pass < 2; pass++)
    {
        uint32_t count = 0;
        for (uint32_t p = 0; p < t->pages; p++)
        {
            const purr_page *mine = t->page[p];
            const purr_page *b = p < base->pages ? base->page[p] : NULL;
            const uint32_t used = used_on(t, p), had = b ? used_on(base, p) : 0u;
            if (!mine || (mine == b && had >= used))
                continue; // The base's own page, with the base's own slots
            const purr_entity_slot *now = (const purr_entity_slot *)purr_page_data(mine);
            const purr_entity_slot *was = b ? (const purr_entity_slot *)purr_page_data(b) : NULL;
            for (uint32_t s = 0; s < used; s++)
            {
                if (!slot_placed(now, was, s, had, apart, archetypes, since))
                    continue;
                if (pass)
                {
                    uint32_t at = purr_placed_start(now[s].entity, out->mask);
                    while (!purr_entity_is_null(out->keys[at]))
                        at = (at + 1u) & out->mask;
                    out->keys[at] = now[s].entity;
                }
                else if (++count > most)
                    return false;
            }
        }
        if (pass || !count)
            return true;
        uint32_t size = 8;
        while (size / 2u < count && size < 0x80000000u)
            size *= 2u;
        out->keys = purr_alloc_zeroed(size, sizeof *out->keys);
        out->mask = size - 1u;
        out->count = count;
    }
    return true;
}
void purr_placed_free(purr_placed *p)
{
    free(p->keys);
    *p = (purr_placed){0};
}

void purr_entities_born_begin(purr_born_iter *it, const purr_entities *t, const uint64_t born)
{
    it->t = t;
    it->born = born;
    it->at = 0u;
    if (born && t->external_birth < born && born >= t->key_clock)
    {
        it->by_births = true;
        it->end = (t->key_clock == born && t->births && t->births->count) ? t->births->capacity : 0u;
    }
    else
    {
        it->by_births = false;
        it->end = purr_entity_slots_used(t);
    }
}

uint32_t purr_entities_born_next(purr_born_iter *it)
{
    const purr_entities *const t = it->t;
    if (it->by_births)
    {
        const struct purr_entity_index *const m = t->births;
        const uint32_t used = purr_entity_slots_used(t);
        while (it->at < it->end)
        {
            const birth_entry *const p = births_at(m, it->at++);
            if (!p || __atomic_load_n(&p->state, __ATOMIC_ACQUIRE) != 2u)
                continue;
            const uint64_t lineage = __atomic_load_n(&p->lineage, __ATOMIC_RELAXED);
            const uint32_t hint = __atomic_load_n(&p->slot, __ATOMIC_RELAXED);
            if (hint < used)
            {
                const purr_entity_slot *const s = slot_of(t, hint);
                if (__atomic_load_n(&s->state, __ATOMIC_ACQUIRE) == PURR_ENTITY_ALIVE &&
                    __atomic_load_n(&s->entity.birth, __ATOMIC_RELAXED) == it->born &&
                    __atomic_load_n(&s->entity.lineage, __ATOMIC_RELAXED) == lineage)
                    return hint;
            }
            const uint32_t at = purr_entity_slot_index_key(t, it->born, lineage);
            if (at != UINT32_MAX)
                return at;
        }
        return UINT32_MAX;
    }
    while (it->at < it->end)
    {
        const uint32_t i = (uint32_t)it->at++;
        const purr_entity_slot *const s = slot_of(t, i);
        if (__atomic_load_n(&s->state, __ATOMIC_ACQUIRE) == PURR_ENTITY_ALIVE &&
            __atomic_load_n(&s->entity.birth, __ATOMIC_RELAXED) == it->born)
            return i;
    }
    return UINT32_MAX;
}

void purr_entities_hash_pages(const purr_entities *t, purr_writer *w)
{
    uint32_t count;
    purr_entity *keys = birth_keys(t, &count);
    purr_write_varint(w, birth_pages(count));
    for (uint32_t p = 0; p < birth_pages(count); p++)
        purr_write_u64(w, purr_hash(keys + (size_t)p * BIRTH_KEYS, birth_used(count, p) * 16u));
    free(keys);
    purr_write_varint(w, t->pages);
    for (uint32_t p = 0; p < t->pages; p++)
        purr_write_u64(w, purr_page_hash(t->page[p], used_on(t, p) * SLOT));
}
void purr_entities_need_pages(const purr_entities *base, purr_needs *n)
{
    uint32_t base_count;
    purr_entity *keys = birth_keys(base, &base_count);
    const uint32_t registry_pages = purr_needs_count(n);
    for (uint32_t p = 0; p < registry_pages; p++)
    {
        const uint32_t used = birth_used(base_count, p);
        purr_needs_put(n, used != 0, used ? purr_hash(keys + (size_t)p * BIRTH_KEYS, used * 16u) : 0u);
    }
    free(keys);
    const uint32_t count = purr_needs_count(n);
    for (uint32_t p = 0; p < count; p++)
    {
        const bool have = p < base->pages;
        purr_needs_put(n, have, have ? purr_page_hash(base->page[p], used_on(base, p) * SLOT) : 0u);
    }
}
