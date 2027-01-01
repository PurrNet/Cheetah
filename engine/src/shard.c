#include "purr/shard.h"

#include <stdlib.h>
#include <string.h>

#include "purr/text.h"

// See purr/shard.h. What generated shard code calls: the record of a tick's
// runs (which code touched what its shard doesn't own, and so is skipped the
// next time the tick runs), Shards.Owns and Shards.delay, and byte lists.

PURR_THREAD_LOCAL uint32_t purr_shard_code;
PURR_THREAD_LOCAL uint32_t purr_shard_occurrence;
PURR_THREAD_LOCAL purr_entity purr_shard_this;
PURR_THREAD_LOCAL int32_t purr_shard_delay_now;

static uint64_t dropped;

uint64_t purr_shard_dropped(void)
{
    return __atomic_load_n(&dropped, __ATOMIC_RELAXED);
}

void purr_shard_note_dropped(const uint32_t count)
{
    __atomic_add_fetch(&dropped, count, __ATOMIC_RELAXED);
}

static PURR_THREAD_LOCAL const void *owner_world;
static PURR_THREAD_LOCAL purr_shard_owner owner_of;
static PURR_THREAD_LOCAL purr_shard_mover moves_of;

static void lock(purr_shard_tick *t)
{
    while (__atomic_exchange_n(&t->lock, 1, __ATOMIC_ACQUIRE)) {
    }
}

static void unlock(purr_shard_tick *t)
{
    __atomic_store_n(&t->lock, 0, __ATOMIC_RELEASE);
}

static int compare(const purr_shard_attempt *a, const purr_shard_attempt *b)
{
    if (a->code != b->code) return a->code < b->code ? -1 : 1;
    const int entity = purr_entity_compare(a->entity, b->entity);
    if (entity) return entity;
    if (a->occurrence != b->occurrence) return a->occurrence < b->occurrence ? -1 : 1;
    const int touched = purr_shard_ref_compare(a->touched, b->touched);
    if (touched) return touched;
    return 0;
}

static int compare_any(const void *a, const void *b)
{
    return compare(a, b);
}

static void note_reference(purr_shard_tick *t, const purr_shard_ref touched)
{
    if (!t) return;
    const purr_shard_attempt a = {purr_shard_code, purr_shard_occurrence, purr_shard_this, touched};
    lock(t);
    if (!a.code) t->unknown = true; // Code that knows no way to wait: no run would leave it out
    if (t->noted_count == t->noted_room) {
        const uint32_t room = t->noted_room ? t->noted_room * 2u : 16u;
        purr_shard_attempt *grown = realloc(t->noted, (size_t)room * sizeof *grown);
        if (!grown) purr_out_of_memory();
        t->noted = grown;
        t->noted_room = room;
    }
    t->noted[t->noted_count++] = a;
    unlock(t);
}

void purr_shard_note(purr_shard_tick *t, const purr_entity touched)
{
    note_reference(t, purr_shard_entity_ref(touched));
}

void purr_shard_note_singleton(purr_shard_tick *t, const uint32_t singleton)
{
    note_reference(t, purr_shard_singleton_ref(singleton));
}

// The first skipped attempt of the code, entity and occurrence, or skip_count
static uint32_t first_skipped(const purr_shard_tick *t, const uint32_t code, const purr_entity entity,
                              const uint32_t occurrence)
{
    const purr_shard_attempt key = {code, occurrence, entity, {{0, 0}, 0}};
    uint32_t lo = 0, hi = t->skip_count;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        if (compare(&t->skip[mid], &key) < 0) lo = mid + 1u;
        else hi = mid;
    }
    return lo;
}

static bool same_run(const purr_shard_attempt *a, const uint32_t code, const purr_entity entity, const uint32_t occurrence)
{
    return a->code == code && purr_entity_equal(a->entity, entity) && a->occurrence == occurrence;
}

bool purr_shard_skips(const purr_shard_tick *t, const uint32_t code, const purr_entity entity, const uint32_t occurrence)
{
    if (!t || !t->skip_count) return false;
    const uint32_t i = first_skipped(t, code, entity, occurrence);
    return i < t->skip_count && same_run(&t->skip[i], code, entity, occurrence);
}

uint32_t purr_shard_touched(const purr_shard_tick *t, const uint32_t code, const purr_entity entity,
                            const uint32_t occurrence, purr_shard_ref *out, const uint32_t capacity)
{
    if (!t) return 0;
    uint32_t count = 0;
    for (uint32_t i = first_skipped(t, code, entity, occurrence);
         i < t->skip_count && same_run(&t->skip[i], code, entity, occurrence); i++) {
        if (out && count < capacity) out[count] = t->skip[i].touched;
        count++;
    }
    return count;
}

bool purr_shard_tick_again(purr_shard_tick *t)
{
    if (!t->noted_count) return false;
    const uint32_t total = t->skip_count + t->noted_count;
    if (total > t->skip_room) {
        purr_shard_attempt *grown = realloc(t->skip, (size_t)total * sizeof *grown);
        if (!grown) purr_out_of_memory();
        t->skip = grown;
        t->skip_room = total;
    }
    memcpy(t->skip + t->skip_count, t->noted, (size_t)t->noted_count * sizeof *t->noted);
    // In one order whatever order threads noted them in, and once each
    qsort(t->skip, total, sizeof *t->skip, compare_any);
    uint32_t kept = 0;
    for (uint32_t i = 0; i < total; i++) {
        if (kept && compare(&t->skip[kept - 1u], &t->skip[i]) == 0) continue;
        t->skip[kept++] = t->skip[i];
    }
    t->skip_count = kept;
    t->noted_count = 0;
    return true;
}

void purr_shard_pair_note(purr_shard_tick *t, const purr_entity a, const purr_entity b, const int32_t delta)
{
    if (!t || purr_entity_is_null(a) || purr_entity_is_null(b) || purr_entity_equal(a, b)) return;
    lock(t);
    if (t->pair_count == t->pair_room) {
        const uint32_t room = t->pair_room ? t->pair_room * 2u : 16u;
        purr_shard_pair *grown = realloc(t->pairs, (size_t)room * sizeof *grown);
        if (!grown) purr_out_of_memory();
        t->pairs = grown;
        t->pair_room = room;
    }
    t->pairs[t->pair_count++] = (purr_shard_pair){a, b, delta};
    unlock(t);
}

void purr_shard_span_note(purr_shard_tick *t, const purr_entity e, const double cx, const double cy, const double cz,
                          const double sx, const double sy, const double sz)
{
    if (!t || purr_entity_is_null(e)) return;
    const double c[3] = {cx, cy, cz}, s[3] = {sx, sy, sz};
    purr_shard_span span = {e, {0}, {0}};
    for (uint32_t k = 0; k < 3u; k++) {
        const double half = (s[k] < 0.0 ? -s[k] : s[k]) * 0.5;
        span.lo[k] = c[k] - half;
        span.hi[k] = c[k] + half;
        if (span.lo[k] != span.lo[k] || span.hi[k] != span.hi[k]) return; // NaN: nowhere
    }
    lock(t);
    if (t->span_count == t->span_room) {
        const uint32_t room = t->span_room ? t->span_room * 2u : 16u;
        purr_shard_span *grown = realloc(t->spans, (size_t)room * sizeof *grown);
        if (!grown) purr_out_of_memory();
        t->spans = grown;
        t->span_room = room;
    }
    t->spans[t->span_count++] = span;
    unlock(t);
}

void purr_shard_tick_begin(purr_shard_tick *t, const uint32_t codes)
{
    t->noted_count = 0;
    t->pair_count = 0; // Each run says it all again
    t->span_count = 0;
    t->runs++;
    if (codes > t->codes) {
        uint32_t *grown = realloc(t->occurrences, (size_t)codes * sizeof *grown);
        if (!grown) purr_out_of_memory();
        t->occurrences = grown;
        t->codes = codes;
    }
    if (t->codes) memset(t->occurrences, 0, (size_t)t->codes * sizeof *t->occurrences);
}

void purr_shard_tick_free(purr_shard_tick *t)
{
    free(t->noted);
    free(t->skip);
    free(t->occurrences);
    free(t->pairs);
    free(t->spans);
    memset(t, 0, sizeof *t);
}

void purr_shard_use(const void *world, const purr_shard_owner owns, const purr_shard_mover moves)
{
    owner_world = world;
    owner_of = owns;
    moves_of = moves;
}

int64_t purr_shard_moves_now(void)
{
    return moves_of ? moves_of(owner_world) : 0;
}

bool purr_shard_owns_now(const purr_entity e)
{
    return !owner_of || owner_of(owner_world, e);
}

const void *purr_shard_world_now(void)
{
    return owner_world;
}

bool purr_shard_next_outgoing(purr_reader *r, purr_shard_outgoing *out)
{
    if (r->at >= r->size) return false;
    out->route = purr_read_u32(r);
    out->target = purr_read_u32(r);
    out->entity.birth = purr_read_u64(r);
    out->entity.lineage = purr_read_u64(r);
    out->number = purr_read_u32(r);
    out->size = purr_read_u32(r);
    out->data = purr_read_bytes(r, out->size);
    return !r->failed && out->data && out->size;
}

bool purr_shard_same_outbox(purr_reader p, purr_reader q, uint32_t sent, const uint32_t through, const uint32_t acked)
{
    purr_shard_outgoing m;
    while (p.at < p.size) {
        const uint32_t start = p.at;
        if (!purr_shard_next_outgoing(&p, &m)) return false;
        if (m.number && m.number <= acked) continue;
        const uint32_t size = p.at - start;
        const uint8_t *other = purr_read_bytes(&q, size);
        if (!other || memcmp(p.data + start, other, size)) return false;
    }
    while (q.at < q.size) {
        if (!purr_shard_next_outgoing(&q, &m) || m.number != ++sent || m.data[0] != PURR_SHARD_ARRIVE) return false;
    }
    return sent == through;
}

const uint8_t *purr_shard_bytes_flat(const purr_list l, uint32_t *size, bool *copied)
{
    const int32_t count = purr_list_count(l);
    *size = count > 0 ? (uint32_t)count : 0u;
    *copied = false;
    if (!*size) return NULL;
    return purr_list_flatten(l, 1, false, copied);
}

void purr_shard_bytes_done(const purr_list l, const uint8_t *flat, const bool copied)
{
    if (flat) purr_list_unflatten(l, (void *)(uintptr_t)flat, 1, false, copied);
}

void purr_shard_bytes_set(purr_list *l, const void *data, const uint32_t size, const uint32_t where)
{
    if (size > INT32_MAX) purr_out_of_memory();
    const uint64_t mark = purr_scratch_mark();
    const purr_list from = purr_list_from(data, (int32_t)size, 1);
    purr_list_set(l, from, 1, where);
    purr_scratch_reset(mark);
}

void purr_shard_bytes_append(purr_list *l, const void *data, const uint32_t size, const uint32_t where)
{
    if (!size) return;
    uint32_t had;
    bool copied;
    const uint8_t *flat = purr_shard_bytes_flat(*l, &had, &copied);
    if ((uint64_t)had + size > INT32_MAX) purr_out_of_memory();
    uint8_t *all = purr_alloc((size_t)had + size);
    if (had) memcpy(all, flat, had);
    purr_shard_bytes_done(*l, flat, copied);
    memcpy(all + had, data, size);
    purr_shard_bytes_set(l, all, had + size, where);
    free(all);
}
