#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/debug.h"
#include "purr/jobs.h"
#include "purr/store.h"
#include "purr/text.h"
#include "purr_test.h"

#if !defined(__wasm__)
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif
#endif

static const uint32_t slot_sizes[4] = {4u, 4u, 4u, 8u};
static const purr_objects_desc slot_desc = {.data_cols = 4u, .col_sizes = slot_sizes, .total_cols = 6u};
// ...of a type whose objects say which each is
static const purr_objects_desc keyed_slot_desc = {.data_cols = 4u, .col_sizes = slot_sizes, .total_cols = 6u, .name = "Slot", .key = 4u};

static void slot_set(purr_store *st, const uint32_t id, const int32_t item, const int32_t count, const float wear)
{
    int32_t *p0 = (int32_t *)(void *)purr_objects_write_at(st, &slot_desc, 0u, 4u, id);
    int32_t *p1 = (int32_t *)(void *)purr_objects_write_at(st, &slot_desc, 1u, 4u, id);
    float *p2 = (float *)(void *)purr_objects_write_at(st, &slot_desc, 2u, 4u, id);
    if (p0) *p0 = item;
    if (p1) *p1 = count;
    if (p2) *p2 = wear;
}

static void slot_key(purr_store *st, const uint32_t id, const uint64_t key)
{
    memcpy(purr_objects_write_at(st, &keyed_slot_desc, 3u, 8u, id), &key, sizeof key);
}

static int32_t slot_count_of(const purr_store *st, const uint32_t id)
{
    const int32_t *p = (const int32_t *)(const void *)purr_objects_read_at(st, 1u, 4u, id);
    return p ? *p : 0;
}

PURR_TEST(store_alloc_free_reuse)
{
    purr_store st = {0};
    PURR_CHECK(purr_objects_read_at(&st, 0u, 4u, 0u) == NULL);
    PURR_CHECK(purr_objects_read_at(&st, 0u, 4u, 1u) == NULL);

    uint32_t ids[2500];
    for (uint32_t i = 0; i < 2500u; i++) {
        ids[i] = purr_objects_alloc_owned(&st, &slot_desc);
        PURR_CHECK(ids[i] == i + 1u);
        slot_set(&st, ids[i], (int32_t)i, (int32_t)(i * 2u), 1.0f);
    }
    PURR_CHECK(st.count == 2500u && st.live_count == 2500u && st.chunks == 3u && st.zct_count == 0u);

    // DRC: releasing puts slot in ZCT without reclaiming yet; data remains readable until reclaim.
    purr_objects_release(&st, &slot_desc, ids[10]);
    purr_objects_release(&st, &slot_desc, ids[500]);
    PURR_CHECK(st.live_count == 2500u && st.zct_count == 2u);
    PURR_CHECK(purr_objects_is_alive(&st, &slot_desc, ids[10]));
    PURR_CHECK(slot_count_of(&st, ids[10]) == 20);

    purr_objects_reclaim(&st, &slot_desc, NULL, NULL);
    PURR_CHECK(st.live_count == 2498u && st.zct_count == 0u);
    PURR_CHECK(!purr_objects_is_alive(&st, &slot_desc, ids[10]));
    PURR_CHECK(!purr_objects_is_alive(&st, &slot_desc, ids[500]));
    PURR_CHECK(slot_count_of(&st, ids[10]) == 0);

    // Reallocation always picks the lowest free slot deterministically.
    const uint32_t r0 = purr_objects_alloc_owned(&st, &slot_desc);
    const uint32_t r1 = purr_objects_alloc_owned(&st, &slot_desc);
    PURR_CHECK(r0 == ids[10] && r1 == ids[500]);
    PURR_CHECK(st.live_count == 2500u);

    // Immediate free frees and zeroes in place, and reuses the same slot on the next alloc.
    purr_objects_release_now(&st, &slot_desc, ids[1500]);
    PURR_CHECK(!purr_objects_is_alive(&st, &slot_desc, ids[1500]));
    PURR_CHECK(slot_count_of(&st, ids[1500]) == 0);
    const uint32_t r2 = purr_objects_alloc_owned(&st, &slot_desc);
    PURR_CHECK(r2 == ids[1500]);

    // Releasing the trailing chunk trims `count` and drops empty trailing chunks.
    for (uint32_t i = 2048u; i < 2500u; i++) purr_objects_release_now(&st, &slot_desc, ids[i]);
    PURR_CHECK(st.count == 2048u && st.chunks == 2u && st.live_count == 2048u);

    purr_objects_free(&st, &slot_desc);
}

PURR_TEST(store_copy_hash_pack_delta)
{
    purr_store base = {0}, cur = {0}, snap = {0}, unpacked = {0}, patched = {0};
    for (uint32_t i = 0; i < 3000u; i++) {
        const uint32_t id = purr_objects_alloc_owned(&base, &slot_desc);
        slot_set(&base, id, (int32_t)i, (int32_t)(i + 7u), 1.5f);
    }
    purr_objects_copy(&cur, &base, &slot_desc);
    const uint64_t h_base = purr_objects_hash(PURR_HASH_START, &base, &slot_desc);
    PURR_CHECK(h_base == purr_objects_hash(PURR_HASH_START, &cur, &slot_desc));

    // Mutate `cur`: `base` must remain unchanged (COW).
    purr_objects_release_now(&cur, &slot_desc, 42u);
    slot_set(&cur, 100u, 999, 1234, 0.25f);
    const uint32_t added = purr_objects_alloc_owned(&cur, &slot_desc);
    PURR_CHECK(added == 42u);
    slot_set(&cur, added, 777, 888, 0.5f);
    purr_objects_release_now(&cur, &slot_desc, 2000u);

    PURR_CHECK(slot_count_of(&base, 100u) == 106);
    PURR_CHECK(slot_count_of(&cur, 100u) == 1234);
    PURR_CHECK(purr_objects_is_alive(&base, &slot_desc, 2000u));
    PURR_CHECK(!purr_objects_is_alive(&cur, &slot_desc, 2000u));
    const uint64_t h_cur = purr_objects_hash(PURR_HASH_START, &cur, &slot_desc);
    PURR_CHECK(h_cur != h_base);

    // Pack and unpack round-trip.
    const uint32_t sz = purr_objects_packed_size(&cur, &slot_desc);
    uint8_t *buf = malloc(sz);
    PURR_CHECK(buf != NULL);
    purr_writer w = {buf, sz, 0u, false, false};
    purr_objects_pack(&cur, &slot_desc, &w);
    PURR_CHECK(!w.overflow && w.size == sz);
    purr_reader r = {buf, sz, 0u, false};
    PURR_CHECK(purr_objects_unpack(&unpacked, &slot_desc, &r) && !r.failed && r.at == sz);
    PURR_CHECK(purr_objects_hash(PURR_HASH_START, &unpacked, &slot_desc) == h_cur);

    // Refcount rebuild validates liveness and rejects dead/OOB handles.
    purr_objects_reset_refs(&unpacked, &slot_desc);
    PURR_CHECK(purr_objects_add_ref_checked(&unpacked, &slot_desc, 0u)); // null handle is valid
    PURR_CHECK(purr_objects_add_ref_checked(&unpacked, &slot_desc, 100u));
    PURR_CHECK(!purr_objects_add_ref_checked(&unpacked, &slot_desc, 2000u)); // freed slot rejected
    PURR_CHECK(!purr_objects_add_ref_checked(&unpacked, &slot_desc, 99999u)); // OOB rejected

    // Delta pack and unpack round-trip.
    purr_objects_copy(&snap, &base, &slot_desc);
    purr_delta_writer dw;
    purr_delta_begin(&dw, true, NULL, 0u, h_cur);
    purr_objects_pack_delta(&cur, &snap, &slot_desc, &dw);
    uint32_t dsize = 0u;
    uint8_t *dbytes = purr_delta_end(&dw, &dsize);
    purr_delta_reader dr;
    uint64_t dhash = 0u;
    PURR_CHECK(purr_delta_open(&dr, dbytes, dsize, true, &dhash) && dhash == h_cur);
    PURR_CHECK(purr_objects_unpack_delta(&patched, &snap, &slot_desc, &dr));
    PURR_CHECK(purr_objects_hash(PURR_HASH_START, &patched, &slot_desc) == h_cur);
    PURR_CHECK(slot_count_of(&patched, 100u) == 1234);
    PURR_CHECK(slot_count_of(&patched, 42u) == 888);
    PURR_CHECK(!purr_objects_is_alive(&patched, &slot_desc, 2000u));

    // Mid-freeing determinism: after freeing slots in different orders, a rollback copy,
    // an unpacked joiner, and a delta-patched world must hand out the exact same slot IDs next.
    purr_objects_release_now(&cur, &slot_desc, 7u);
    purr_objects_release_now(&cur, &slot_desc, 1500u);
    purr_store rollback = {0}, joined = {0};
    purr_objects_copy(&rollback, &cur, &slot_desc);
    const uint32_t sz2 = purr_objects_packed_size(&cur, &slot_desc);
    uint8_t *buf2 = malloc(sz2);
    PURR_CHECK(buf2 != NULL);
    purr_writer w2 = {buf2, sz2, 0u, false, false};
    purr_objects_pack(&cur, &slot_desc, &w2);
    purr_reader r2 = {buf2, sz2, 0u, false};
    PURR_CHECK(purr_objects_unpack(&joined, &slot_desc, &r2) && !r2.failed);
    for (int k = 0; k < 5; k++) {
        const uint32_t a = purr_objects_alloc_owned(&cur, &slot_desc);
        const uint32_t b = purr_objects_alloc_owned(&rollback, &slot_desc);
        const uint32_t c = purr_objects_alloc_owned(&joined, &slot_desc);
        PURR_CHECK(a == b && b == c);
    }
    free(buf2);
    purr_objects_free(&rollback, &slot_desc);
    purr_objects_free(&joined, &slot_desc);

    free(dbytes);
    free(buf);
    purr_objects_free(&base, &slot_desc);
    purr_objects_free(&cur, &slot_desc);
    purr_objects_free(&snap, &slot_desc);
    purr_objects_free(&unpacked, &slot_desc);
    purr_objects_free(&patched, &slot_desc);
}

// A world that was loaded from another has that one's pages where they're the same, and that one goes on being written: so
// does one whose pages were hashed to say what it lacks. Neither may write what the other has, or keep the hash of what was
static uint32_t chunks_of_its_own(const purr_store *st)
{
    uint32_t n = 0u;
    for (uint32_t c = 0; c < st->chunks; c++) n += !st->none || st->pages[c * slot_desc.total_cols + slot_desc.data_cols] != st->none[slot_desc.data_cols];
    return n;
}

static void same_store(const purr_store *a, const purr_store *b)
{
    PURR_CHECK(a->count == b->count && a->live_count == b->live_count && a->chunks == b->chunks);
    PURR_CHECK(purr_objects_hash(PURR_HASH_START, a, &slot_desc) == purr_objects_hash(PURR_HASH_START, b, &slot_desc));
    for (uint32_t id = 1u; id <= a->count; id++) {
        if (purr_objects_is_alive(a, &slot_desc, id) != purr_objects_is_alive(b, &slot_desc, id) || slot_count_of(a, id) != slot_count_of(b, id)) {
            PURR_CHECK(!"another object");
            return;
        }
    }
}

// A chunk that no object is in takes no memory, costs a copy nothing and isn't in what's packed, and is a chunk as any
// for whoever makes one there
PURR_TEST(store_chunks_with_no_object)
{
    purr_store st = {0}, copy = {0}, back = {0}, next = {0};
    for (uint32_t i = 0; i < 9000u; i++) slot_set(&st, purr_objects_alloc_owned(&st, &slot_desc), (int32_t)i, (int32_t)i + 3, 2.0f);
    purr_objects_copy(&copy, &st, &slot_desc);
    const uint32_t whole = purr_objects_packed_size(&st, &slot_desc);
    PURR_CHECK(whole == 8u + 8u + 8u * 128u + 104u + 9000u * 20u);
    // All but the first 5, every third of those around 5000, and the last
    for (uint32_t id = 6u; id < 9000u; id++) if (id < 4990u || id >= 5020u || id % 3u) purr_objects_release(&st, &slot_desc, id);
    purr_objects_reclaim(&st, &slot_desc, NULL, NULL);
    PURR_CHECK(st.count == 9000u && st.chunks == 9u && st.live_count == 16u);
    PURR_CHECK(chunks_of_its_own(&st) == 3u && chunks_of_its_own(&copy) == 9u);
    const uint32_t small = purr_objects_packed_size(&st, &slot_desc);
    PURR_CHECK(small == 8u + 8u + 2u * 128u + 104u + 16u * 20u);

    static uint8_t bytes[1u << 20];
    purr_writer w = {bytes, sizeof bytes, 0u, false, false};
    purr_objects_pack(&st, &slot_desc, &w);
    PURR_CHECK(!w.overflow && w.size == small);
    for (uint32_t cut = 0; cut < small; cut += cut < 40u ? 1u : 37u) { // Bytes that end early are none
        purr_store none = {0};
        purr_reader r = {bytes, cut, 0u, false};
        PURR_CHECK(!purr_objects_unpack(&none, &slot_desc, &r));
        purr_objects_free(&none, &slot_desc);
    }
    purr_reader r = {bytes, small, 0u, false};
    PURR_REQUIRE(purr_objects_unpack(&back, &slot_desc, &r));
    PURR_CHECK(r.at == small && chunks_of_its_own(&back) == 3u);
    same_store(&st, &back);
    purr_objects_reset_refs(&back, &slot_desc);
    PURR_CHECK(chunks_of_its_own(&back) == 3u);

    // ...as a delta
    purr_delta_writer d;
    purr_delta_begin(&d, true, NULL, 0u, 1u);
    purr_objects_pack_delta(&st, &copy, &slot_desc, &d);
    uint32_t delta_size = 0u;
    uint8_t *const delta = purr_delta_end(&d, &delta_size);
    purr_delta_reader in;
    uint64_t said = 0u;
    PURR_REQUIRE(purr_delta_open(&in, delta, delta_size, true, &said));
    PURR_REQUIRE(purr_objects_unpack_delta(&next, &copy, &slot_desc, &in));
    PURR_CHECK(chunks_of_its_own(&next) == 3u);
    same_store(&st, &next);
    free(delta);

    // Another there, which the copy of the store made before it doesn't have
    purr_objects_copy(&copy, &st, &slot_desc);
    PURR_CHECK(copy.none[0] == st.none[0] && copy.pages[6u] == st.pages[6u]);
    for (uint32_t i = 0; i < 1100u; i++) slot_set(&st, purr_objects_alloc_owned(&st, &slot_desc), 7, 8, 9.0f);
    PURR_CHECK(chunks_of_its_own(&st) == 4u && chunks_of_its_own(&copy) == 3u && st.count == 9000u);
    PURR_CHECK(purr_objects_is_alive(&st, &slot_desc, 1030u) && slot_count_of(&st, 1030u) == 8);
    PURR_CHECK(!purr_objects_is_alive(&copy, &slot_desc, 1030u) && slot_count_of(&copy, 1030u) == 0);
    same_store(&copy, &back);
    // The last of them gone, all after them are
    for (uint32_t id = 1u; id <= st.count; id++) if (id > 5u && purr_objects_is_alive(&st, &slot_desc, id)) purr_objects_release(&st, &slot_desc, id);
    purr_objects_reclaim(&st, &slot_desc, NULL, NULL);
    PURR_CHECK(st.count == 5u && st.chunks == 1u);

    purr_objects_free(&st, &slot_desc);
    purr_objects_free(&copy, &slot_desc);
    purr_objects_free(&back, &slot_desc);
    purr_objects_free(&next, &slot_desc);
}

PURR_TEST(store_a_deltas_base_goes_on)
{
    purr_store base = {0}, now = {0}, loaded = {0};
    for (uint32_t i = 0; i < 1500u; i++) slot_set(&base, purr_objects_alloc_owned(&base, &slot_desc), (int32_t)i, (int32_t)i, 1.5f);
    purr_objects_copy(&now, &base, &slot_desc);
    slot_set(&now, 1200u, 5, 6, 7.0f);
    const uint64_t hash = purr_objects_hash(PURR_HASH_START, &now, &slot_desc);
    slot_set(&base, 3u, 1, 2, 3.0f); // Its pages are its own again, which it writes with no question asked
    slot_set(&now, 3u, 1, 2, 3.0f);

    purr_delta_writer d;
    purr_delta_begin(&d, true, NULL, 0u, hash);
    purr_objects_pack_delta(&now, &base, &slot_desc, &d);
    uint32_t size = 0u;
    uint8_t *bytes = purr_delta_end(&d, &size);
    purr_delta_reader r;
    uint64_t said = 0u;
    PURR_REQUIRE(purr_delta_open(&r, bytes, size, true, &said) && purr_objects_unpack_delta(&loaded, &base, &slot_desc, &r));
    PURR_CHECK(purr_objects_read_at(&loaded, 1u, 4u, 3u) == purr_objects_read_at(&base, 1u, 4u, 3u)); // One page, of both
    slot_set(&base, 3u, 9, 9, 9.0f);
    PURR_CHECK(slot_count_of(&base, 3u) == 9 && slot_count_of(&loaded, 3u) == 2);
    slot_set(&loaded, 4u, 8, 8, 8.0f);
    PURR_CHECK(slot_count_of(&base, 4u) == 3 && slot_count_of(&loaded, 4u) == 8);

    // What it lacks of `now`: its first page of counts, which it wrote. Then it writes it as `now` has it, and lacks nothing
    uint8_t hashes[512], lacks[2][64];
    purr_writer w = {hashes, sizeof hashes, 0u, false, false};
    purr_objects_hash_pages(&now, &slot_desc, &w);
    PURR_REQUIRE(!w.overflow);
    slot_set(&base, 1200u, 5, 6, 7.0f);
    uint32_t lacked[2];
    for (int time = 0; time < 2; time++) {
        purr_needs n;
        purr_needs_begin(&n, hashes, w.size, lacks[time], sizeof lacks[time]);
        purr_objects_need_pages(&base, &slot_desc, &n);
        lacked[time] = purr_needs_end(&n);
        slot_set(&base, 3u, 1, 2, 3.0f);
    }
    PURR_CHECK(lacked[0] != lacked[1] || memcmp(lacks[0], lacks[1], lacked[0]) != 0);
    PURR_CHECK(purr_objects_hash(PURR_HASH_START, &base, &slot_desc) == purr_objects_hash(PURR_HASH_START, &now, &slot_desc));
    free(bytes);
    purr_objects_free(&base, &slot_desc);
    purr_objects_free(&now, &slot_desc);
    purr_objects_free(&loaded, &slot_desc);
}

#if !defined(__wasm__)
typedef struct {
    void (*work)(void *context, uint32_t thread);
    void *context;
    uint32_t thread;
} store_worker_arg;

#ifdef _WIN32
static DWORD WINAPI store_worker_entry(LPVOID p)
{
    store_worker_arg *a = p;
    a->work(a->context, a->thread);
    return 0;
}
#else
static void *store_worker_entry(void *p)
{
    store_worker_arg *a = p;
    a->work(a->context, a->thread);
    return NULL;
}
#endif

static void store_pool_run(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    store_worker_arg args[4];
#ifdef _WIN32
    HANDLE threads[3];
    for (uint32_t i = 0; i < 3u; i++) {
        args[i + 1u] = (store_worker_arg){work, context, i + 1u};
        threads[i] = CreateThread(NULL, 0, store_worker_entry, &args[i + 1u], 0, NULL);
    }
    work(context, 0u);
    WaitForMultipleObjects(3u, threads, TRUE, INFINITE);
    for (uint32_t i = 0; i < 3u; i++) CloseHandle(threads[i]);
#else
    pthread_t threads[3];
    for (uint32_t i = 0; i < 3u; i++) {
        args[i + 1u] = (store_worker_arg){work, context, i + 1u};
        pthread_create(&threads[i], NULL, store_worker_entry, &args[i + 1u]);
    }
    work(context, 0u);
    for (uint32_t i = 0; i < 3u; i++) pthread_join(threads[i], NULL);
#endif
}

typedef struct {
    purr_store store;
    uint32_t rows;
    uint32_t *handles;
} sharded_world;

typedef struct {
    uint32_t id;
    int32_t seed;
} sharded_entry;

static uint32_t sharded_sys_count(const void *world, uint64_t *work)
{
    const sharded_world *w = world;
    *work = (uint64_t)w->rows * 8000u;
    return 1u;
}

static void sharded_sys_apply(purr_store *st, const uint32_t id, const int32_t seed)
{
    int32_t *p = (int32_t *)(void *)purr_objects_write_at(st, &slot_desc, 1u, 4u, id);
    if (p) *p = (int32_t)((uint32_t)(*p) * 3u + (uint32_t)seed);
}

static void sharded_sys_run(void *world, const uint32_t task, const uint32_t pieces)
{
    sharded_world *w = world;
    purr_gather *const log = purr_task_gather;
    const uint32_t from = (uint32_t)((uint64_t)w->rows * task / pieces);
    const uint32_t to = (uint32_t)((uint64_t)w->rows * (task + 1u) / pieces);
    for (uint32_t i = from; i < to; i++) {
        const uint32_t id = w->handles[i];
        if (log) {
            const sharded_entry e = {id, (int32_t)i};
            purr_gather_push_to(log, 1u, &e, (uint32_t)sizeof e, purr_objects_gather_share(id));
        } else {
            sharded_sys_apply(&w->store, id, (int32_t)i);
        }
    }
}

static void sharded_replay_some(sharded_world *w, const purr_gather *gs, const uint32_t gn, const uint32_t share)
{
    for (uint32_t t = 0; t < gn; t++) {
        purr_gather_walk walk = purr_gather_begin(&gs[t], share);
        for (const uint8_t *at; (at = purr_gather_next(&walk));) {
            sharded_entry e;
            memcpy(&e, at + 8u, sizeof e);
            sharded_sys_apply(&w->store, e.id, e.seed);
        }
    }
}

static void sharded_replay_share(void *ctx, const uint32_t task)
{
    const purr_gather_run *run = ctx;
    sharded_replay_some(run->world, run->logs, run->tasks, run->share[task]);
}

static void sharded_sys_done(void *world)
{
    purr_gather_run run;
    run.world = world;
    run.logs = purr_gathered(&run.tasks);
    if (purr_gather_shared(&run, 40u)) purr_parallel_for(run.count, sharded_replay_share, &run, run.cost);
    else sharded_replay_some(world, run.logs, run.tasks, PURR_GATHER_ALL);
}

PURR_TEST(store_parallel_sharded_gather_matches_serial)
{
    const uint32_t objects = 5000u;
    const uint32_t rows = 10000u;
    sharded_world serial = {0}, parallel = {0};
    purr_store snap = {0};
    serial.rows = parallel.rows = rows;
    serial.handles = parallel.handles = malloc(rows * sizeof *serial.handles);
    PURR_CHECK(serial.handles != NULL);

    for (uint32_t i = 0; i < objects; i++) {
        const uint32_t id = purr_objects_alloc_owned(&serial.store, &slot_desc);
        slot_set(&serial.store, id, (int32_t)i, (int32_t)(i + 1u), 1.0f);
    }
    // Adjacent rows share the same object (2 rows per object), plus cross-chunk hits,
    // and mutations are non-commutative (`count = count * 3 + row`).
    for (uint32_t i = 0; i < rows; i++) {
        serial.handles[i] = (i / 2u) + 1u;
    }
    purr_objects_copy(&parallel.store, &serial.store, &slot_desc);
    // Keep a snapshot copy so pages start shared (refs == 2), exercising concurrent COW.
    purr_objects_copy(&snap, &parallel.store, &slot_desc);

    const purr_system_tasks sys = {
        .count = sharded_sys_count, .run = sharded_sys_run, .done = sharded_sys_done, .splits = true, .name = "sharded"
    };
    purr_queue q = {0};
    purr_entities ents = {0};
    const purr_tick_systems tick = {&sys, 1u, NULL, &q, &ents};
    const purr_jobs pool = {.threads = 4u, .run = store_pool_run};

    for (int round = 0; round < 5; round++) {
        sharded_sys_run(&serial, 0u, 1u);
        purr_run_systems(&parallel, &tick, &pool);
        // Re-snapshot between rounds so every round exercises concurrent COW page cloning.
        purr_objects_copy(&snap, &parallel.store, &slot_desc);
        PURR_CHECK(purr_objects_hash(PURR_HASH_START, &serial.store, &slot_desc)
                   == purr_objects_hash(PURR_HASH_START, &parallel.store, &slot_desc));
    }

    for (uint32_t i = 1u; i <= objects; i++) {
        PURR_CHECK(slot_count_of(&serial.store, i) == slot_count_of(&parallel.store, i));
    }

    free(serial.handles);
    purr_objects_free(&serial.store, &slot_desc);
    purr_objects_free(&parallel.store, &slot_desc);
    purr_objects_free(&snap, &slot_desc);
    purr_queue_free(&q);
    purr_entities_free(&ents);
}
#endif

// Cycle collection tests: 2-node ring, 50,000-node ring (stack safety), cross-type ring A <-> B,
// ring holding a non-cyclic child, and live ring with external ref kept alive.
static const uint32_t node_sizes[2] = {4u, 4u}; // [0]=next_id (same or partner store), [1]=child_id (non-cyclic store)
static const purr_objects_desc node_desc = {.data_cols = 2u, .col_sizes = node_sizes, .total_cols = 4u};

typedef struct cycle_ctx {
    purr_store stores[3]; // 0: NodeA (can_cycle, scc=0), 1: NodeB (can_cycle, scc=0), 2: Leaf (acyclic, scc=-1)
} cycle_ctx;

static void node_a_visit(void *ctx_v, const uint32_t id, const purr_objects_edge_fn edge, void *cc)
{
    const cycle_ctx *c = ctx_v;
    const uint32_t *next = (const uint32_t *)(const void *)purr_objects_read_at(&c->stores[0], 0u, 4u, id);
    if (next && *next) {
        // High bit distinguishes cross-store edge (to store 1) vs self-store edge (to store 0).
        const uint32_t target_store = (*next & 0x80000000u) ? 1u : 0u;
        const uint32_t target_id = *next & 0x7fffffffu;
        if (target_id) edge(cc, target_store, target_id);
    }
}

static void node_a_drop(void *ctx_v, const uint32_t id)
{
    cycle_ctx *c = ctx_v;
    const uint32_t *next = (const uint32_t *)(const void *)purr_objects_read_at(&c->stores[0], 0u, 4u, id);
    if (next && *next) {
        const uint32_t target_store = (*next & 0x80000000u) ? 1u : 0u;
        const uint32_t target_id = *next & 0x7fffffffu;
        if (target_id) purr_objects_release(&c->stores[target_store], &node_desc, target_id);
    }
    const uint32_t *leaf = (const uint32_t *)(const void *)purr_objects_read_at(&c->stores[0], 1u, 4u, id);
    if (leaf && *leaf) purr_objects_release(&c->stores[2], &slot_desc, *leaf);
}

static void node_b_visit(void *ctx_v, const uint32_t id, const purr_objects_edge_fn edge, void *cc)
{
    const cycle_ctx *c = ctx_v;
    const uint32_t *next = (const uint32_t *)(const void *)purr_objects_read_at(&c->stores[1], 0u, 4u, id);
    if (next && *next) edge(cc, 0u, *next);
}

static void node_b_drop(void *ctx_v, const uint32_t id)
{
    cycle_ctx *c = ctx_v;
    const uint32_t *next = (const uint32_t *)(const void *)purr_objects_read_at(&c->stores[1], 0u, 4u, id);
    if (next && *next) purr_objects_release(&c->stores[0], &node_desc, *next);
}

static void cycle_reclaim_all(cycle_ctx *c, const bool rings)
{
    static const purr_objects_cycle_hooks hooks[3] = {
        {&node_desc, node_a_visit, node_a_drop, 0, NULL},
        {&node_desc, node_b_visit, node_b_drop, 0, NULL},
        {&slot_desc, NULL, NULL, -1, NULL},
    };
    bool again = true;
    while (again) {
        again = false;
        if (c->stores[0].zct_count) { again = true; purr_objects_reclaim_slow(&c->stores[0], &node_desc, node_a_drop, c); }
        if (c->stores[1].zct_count) { again = true; purr_objects_reclaim_slow(&c->stores[1], &node_desc, node_b_drop, c); }
        if (c->stores[2].zct_count) { again = true; purr_objects_reclaim_slow(&c->stores[2], &slot_desc, NULL, c); }
        if (!again && (rings || purr_objects_collect_due(&c->stores[0].collect_at, c->stores[0].live_count + c->stores[1].live_count))) {
            if (purr_objects_collect_cycles(c->stores, 3u, hooks, c)) again = true;
        }
    }
}

// ---- A system's runs on threads: rows that make objects, whatever task each is in

static const uint32_t bag_sizes[3] = {4u, 4u, 4u};
static const purr_objects_desc bag_desc = {.data_cols = 3u, .col_sizes = bag_sizes, .total_cols = 5u, .name = "Bag", .rows = true, .index = 1u};
enum { SLOTS, BAGS, BAG_SLOT = 0, BAG_NEXT, BAG_SAYS, MOST_ENTITIES = 700, HAS = 4 };

static uint32_t *bag_at(purr_store *stores, const uint32_t id, const uint32_t col)
{
    return (uint32_t *)(void *)purr_objects_write_at(&stores[BAGS], &bag_desc, col, 4u, id);
}

static uint32_t bag_has(const purr_store *stores, const uint32_t id, const uint32_t col)
{
    return *(const uint32_t *)(const void *)purr_objects_read_at(&stores[BAGS], col, 4u, id);
}

static void bag_land(void *ctx, const uint32_t id)
{
    purr_store *const stores = ctx;
    purr_objects_retain(&stores[SLOTS], &slot_desc, bag_has(stores, id, BAG_SLOT));
    purr_objects_retain(&stores[BAGS], &bag_desc, bag_has(stores, id, BAG_NEXT));
}

static void bag_drop(void *ctx, const uint32_t id)
{
    purr_store *const stores = ctx;
    purr_objects_release(&stores[SLOTS], &slot_desc, bag_has(stores, id, BAG_SLOT));
    purr_objects_release(&stores[BAGS], &bag_desc, bag_has(stores, id, BAG_NEXT));
}

static const purr_objects_cycle_hooks runs_hooks[2] = {{&slot_desc, NULL, NULL, -1, NULL}, {&bag_desc, NULL, bag_drop, -1, bag_land}};
static const purr_objects_part runs_part = {.makes = (const uint16_t[]){SLOTS, BAGS}, .make_count = 2u, .stores = 2u};

typedef struct runs_world {
    purr_store stores[2];
    uint32_t count, tick, most;
    uint32_t bags[MOST_ENTITIES][HAS], slots[MOST_ENTITIES][HAS];
    uint32_t lent[MOST_ENTITIES]; // What no row changes, and any may read: a slot each
} runs_world;

static uint32_t rolled(uint32_t *seed, const uint32_t below)
{
    *seed = *seed * 1664525u + 1013904223u;
    return (uint32_t)((uint64_t)(*seed ^ *seed >> 15) * below >> 32);
}

static uint32_t slot_made(purr_store *stores, const uint32_t says)
{
    const uint32_t id = purr_objects_alloc(&stores[SLOTS], &slot_desc);
    slot_set(&stores[SLOTS], id, (int32_t)says, (int32_t)says + 1, 0.0f);
    return id;
}

static uint32_t bag_made(purr_store *stores, const uint32_t slot, const uint32_t next, const uint32_t says)
{
    const uint32_t id = purr_objects_alloc_row(&stores[BAGS], &bag_desc);
    *bag_at(stores, id, BAG_SLOT) = slot;
    *bag_at(stores, id, BAG_NEXT) = next;
    *bag_at(stores, id, BAG_SAYS) = says;
    return id;
}

static void runs_one_row(runs_world *w, purr_store *stores, const uint32_t e)
{
    uint32_t seed = e * 7919u + w->tick * 104729u;
    for (uint32_t n = rolled(&seed, 6u); n-- > 0u;) {
        uint32_t *const bag = &w->bags[e][rolled(&seed, HAS)], *const slot = &w->slots[e][rolled(&seed, HAS)];
        switch (rolled(&seed, 9u)) {
        case 0: purr_objects_assign(&stores[SLOTS], &slot_desc, slot, slot_made(stores, seed)); break;
        case 1: (void)slot_made(stores, seed); break; // Nothing has it
        case 2: purr_objects_assign(&stores[BAGS], &bag_desc, bag, bag_made(stores, *slot, 0u, seed)); break;
        case 3: { // One in the other, and only the first has the rest
            uint32_t next = rolled(&seed, 2u) ? *bag : 0u;
            for (uint32_t k = rolled(&seed, w->most); k-- > 0u;) next = bag_made(stores, rolled(&seed, 2u) ? slot_made(stores, k) : *slot, next, k);
            if (rolled(&seed, 3u)) purr_objects_assign(&stores[BAGS], &bag_desc, bag, next);
            break;
        }
        case 4: purr_objects_assign(&stores[BAGS], &bag_desc, bag, 0u); break;
        case 5: purr_objects_assign(&stores[SLOTS], &slot_desc, slot, w->lent[rolled(&seed, w->count)]); break; // Another's, that it can't change
        case 6: purr_objects_assign_now(&stores[SLOTS], &slot_desc, slot, 0u); break;
        case 7: { // Given, taken back and given again
            const uint32_t made = bag_made(stores, slot_made(stores, seed), *bag, seed);
            purr_objects_assign(&stores[BAGS], &bag_desc, bag, made);
            const uint32_t held = *bag;
            purr_objects_assign(&stores[BAGS], &bag_desc, bag, 0u);
            if (rolled(&seed, 2u)) purr_objects_assign(&stores[BAGS], &bag_desc, bag, held);
            break;
        }
        default: if (*bag) purr_objects_assign(&stores[BAGS], &bag_desc, bag, bag_has(stores, *bag, BAG_NEXT)); break;
        }
    }
}

static void runs_no_heap(void *world) { (void)world; }

static const uint64_t runs_rows = 1u << BAGS, runs_later = 1u << SLOTS, runs_all = 1u << BAGS | 1u << SLOTS;

// A tick of it in runs, as `tasks` tasks whose rows take turns. (Of 700 entities' objects enough go for runs of their own)
static uint32_t runs_tick(runs_world *w, const uint32_t tasks, uint32_t turns)
{
    purr_store *views[PURR_HEAP_RUNS];
    uint32_t at[PURR_HEAP_RUNS], left = 0u;
    purr_stores_runs_begin(w->stores, runs_hooks, &runs_part);
    for (uint32_t t = 0; t < tasks; t++) {
        views[t] = purr_stores_run_enter(w->stores, runs_hooks, &runs_part);
        at[t] = 0u;
    }
    left = w->count;
    purr_stores_rows(&runs_rows, &runs_later);
    const uint32_t was = purr_heap_run_enter(0u);
    while (left) {
        const uint32_t t = rolled(&turns, tasks), from = PURR_HEAP_RUNS * t / tasks, to = PURR_HEAP_RUNS * (t + 1u) / tasks;
        while (at[t] < w->count && (at[t] * 2654435761u >> 27 < from || at[t] * 2654435761u >> 27 >= to)) at[t]++;
        if (at[t] == w->count) continue;
        (void)purr_heap_run_enter(at[t] * 2654435761u >> 27);
        runs_one_row(w, views[t], at[t]++);
        purr_stores_run_row(views[t], runs_hooks, &runs_part);
        left--;
    }
    purr_heap_run_leave(was);
    purr_stores_rows(NULL, NULL);
    for (uint32_t t = 0; t < tasks; t++) purr_stores_run_leave(views[t], &runs_part);
    purr_stores_runs_end(w->stores, runs_hooks, &runs_part);
    const purr_objects_heaps heaps = {w, runs_no_heap, runs_no_heap};
    const uint32_t gone = w->stores[SLOTS].zct_count + w->stores[BAGS].zct_count;
    purr_stores_runs_reclaim(w->stores, runs_hooks, &runs_part, &heaps, &runs_all, 2u);
    PURR_CHECK(!w->stores[SLOTS].in_runs && !w->stores[BAGS].in_runs);
    w->tick++;
    return gone;
}

// ...and with too little to do for it
static void few_tick(runs_world *w)
{
    static const uint16_t rows[] = {BAGS};
    purr_stores_rows(&runs_rows, &runs_later);
    for (uint32_t e = 0; e < w->count; e++) {
        runs_one_row(w, w->stores, e);
        if (purr_objects_rows_kept) purr_stores_land(w->stores, runs_hooks, rows, 1u, w->stores);
        PURR_CHECK(!purr_objects_rows_kept && !w->stores[BAGS].kept_count);
    }
    purr_stores_rows(NULL, NULL);
    PURR_CHECK(purr_stores_any_gone(w->stores, 2u) == ((w->stores[SLOTS].zct_count | w->stores[BAGS].zct_count) != 0u));
    purr_stores_reclaim(w->stores, runs_hooks, &runs_all, 2u, w->stores);
    w->tick++;
}

static uint64_t runs_hash(const runs_world *w)
{
    uint64_t h = purr_hash_more(PURR_HASH_START, w->bags, sizeof w->bags);
    h = purr_hash_more(h, w->slots, sizeof w->slots);
    return purr_objects_hash(purr_objects_hash(h, &w->stores[SLOTS], &slot_desc), &w->stores[BAGS], &bag_desc);
}

static void runs_copy(runs_world *to, const runs_world *from)
{
    const purr_objects_desc *const descs[] = {runs_hooks[0].desc, runs_hooks[1].desc};
    purr_stores_copy(to->stores, from->stores, descs, 2u);
    memcpy(&to->count, &from->count, sizeof *to - offsetof(runs_world, count));
}

static void runs_free_world(runs_world *w)
{
    for (uint32_t s = 0; s < 2u; s++) purr_objects_free(&w->stores[s], runs_hooks[s].desc);
}

static bool runs_from_bytes(runs_world *to, const runs_world *from, uint8_t *bytes, const uint32_t room)
{
    memset(to, 0, sizeof *to);
    memcpy(&to->count, &from->count, sizeof *to - offsetof(runs_world, count));
    for (uint32_t s = 0; s < 2u; s++) {
        purr_writer out = {bytes, room, 0u, false, false};
        purr_objects_pack(&from->stores[s], runs_hooks[s].desc, &out);
        PURR_CHECK(!out.overflow && out.size == purr_objects_packed_size(&from->stores[s], runs_hooks[s].desc));
        purr_reader in = {bytes, out.size, 0u, false};
        if (!purr_objects_unpack(&to->stores[s], runs_hooks[s].desc, &in) || in.at != in.size) return false;
        purr_objects_reset_refs(&to->stores[s], runs_hooks[s].desc);
    }
    bool ok = true;
    for (uint32_t e = 0; e < to->count; e++) {
        for (uint32_t k = 0; k < HAS; k++) {
            ok &= purr_objects_add_ref_checked(&to->stores[BAGS], &bag_desc, to->bags[e][k]);
            ok &= purr_objects_add_ref_checked(&to->stores[SLOTS], &slot_desc, to->slots[e][k]);
        }
        ok &= purr_objects_add_ref_checked(&to->stores[SLOTS], &slot_desc, to->lent[e]);
    }
    for (uint32_t id = 1u; id <= to->stores[BAGS].count; id++) {
        if (!purr_objects_is_alive(&to->stores[BAGS], &bag_desc, id)) continue;
        ok &= purr_objects_add_ref_checked(&to->stores[BAGS], &bag_desc, bag_has(to->stores, id, BAG_NEXT));
        ok &= purr_objects_add_ref_checked(&to->stores[SLOTS], &slot_desc, bag_has(to->stores, id, BAG_SLOT));
    }
    return ok;
}

// Every object's count is how many places have it, and none has no place
static void runs_check(const runs_world *w, const runs_world *counted)
{
    for (uint32_t s = 0; s < 2u; s++) {
        const purr_store *const a = &w->stores[s], *const b = &counted->stores[s];
        const uint32_t counts = runs_hooks[s].desc->data_cols + 1u;
        PURR_CHECK(a->count == b->count && a->live_count == b->live_count && a->twice == b->twice && a->chunks == b->chunks);
        PURR_CHECK(!a->zct_count && !(((const uint8_t *)w->stores[0].told)[s] & PURR_STORE_TOLD_GONE)); // (All that went is gone)
        PURR_CHECK(a->first_free_chunk == b->first_free_chunk && (a->chunks < 2u || !memcmp(a->chunk_free_mask, b->chunk_free_mask, 2u * (a->chunks - 1u))));
        uint32_t wrong = 0u;
        for (uint32_t id = 1u; id <= a->count; id++) {
            const uint32_t ours = *(const uint32_t *)(const void *)purr_objects_read_at(a, counts, 4u, id);
            const uint32_t theirs = *(const uint32_t *)(const void *)purr_objects_read_at(b, counts, 4u, id);
            wrong += ours != theirs || (theirs == 0u) == purr_objects_is_alive(a, runs_hooks[s].desc, id);
        }
        PURR_CHECK(wrong == 0u);
    }
}

// What an entity has, whatever numbers its objects have
static uint64_t runs_says(const runs_world *w)
{
    uint64_t h = PURR_HASH_START;
    for (uint32_t e = 0; e < w->count; e++) {
        for (uint32_t k = 0; k < HAS; k++) {
            h = purr_hash_u64(h, (uint64_t)slot_count_of(&w->stores[SLOTS], w->slots[e][k]));
            for (uint32_t id = w->bags[e][k]; id; id = bag_has(w->stores, id, BAG_NEXT)) {
                h = purr_hash_u64(h, bag_has(w->stores, id, BAG_SAYS) ^ (uint64_t)slot_count_of(&w->stores[SLOTS], bag_has(w->stores, id, BAG_SLOT)) << 32);
            }
        }
    }
    return h;
}

PURR_TEST(store_objects_made_in_runs_are_the_same_in_any_tasks)
{
    static const uint32_t counts[] = {3u, 90u, 700u}, mosts[] = {4u, 60u, 12u};
    static runs_world one, many, was, back, few;
    static uint8_t bytes[1u << 23];
    for (uint32_t game = 0; game < 3u; game++) {
        one.count = counts[game];
        one.most = mosts[game];
        for (uint32_t e = 0; e < one.count; e++) {
            one.lent[e] = slot_made(one.stores, 90000u + e);
            purr_objects_retain(&one.stores[SLOTS], &slot_desc, one.lent[e]);
        }
        purr_stores_reclaim(one.stores, runs_hooks, NULL, 2u, one.stores);
        runs_copy(&many, &one);
        runs_copy(&few, &one);
        uint32_t in_runs = 0u;
        for (uint32_t t = 0; t < 40u; t++) {
            runs_copy(&was, &one);
            const uint64_t before = runs_hash(&was);
            const bool little = t % 11u == 5u; // (A tick with too little to do, in between)
            if (little) few_tick(&one);
            else if (runs_tick(&one, 1u, t) >= PURR_OBJECTS_GONE_RUNS) in_runs++;
            const uint64_t after = runs_hash(&one);
            if (little) few_tick(&many);
            else runs_tick(&many, t % 2u ? 2u : 8u, t * 31u + 7u);
            PURR_REQUIRE(runs_hash(&many) == after);
            PURR_CHECK(runs_hash(&was) == before);
            PURR_REQUIRE(runs_from_bytes(&back, &was, bytes, sizeof bytes));
            if (little) few_tick(&back);
            else runs_tick(&back, 32u, t + 99u);
            PURR_CHECK(runs_hash(&back) == after); // (And again, from the bytes of the tick before)
            runs_free_world(&back);
            PURR_REQUIRE(runs_from_bytes(&back, &many, bytes, sizeof bytes));
            runs_check(&many, &back);
            runs_free_world(&back);
            few_tick(&few); // The same game in the entities' order, with numbers of its own
            PURR_CHECK(runs_says(&few) == runs_says(&one) && few.stores[BAGS].live_count == one.stores[BAGS].live_count);
        }
        PURR_CHECK(game < 2u || in_runs > 10u);
        runs_free_world(&one);
        runs_free_world(&many);
        runs_free_world(&was);
        runs_free_world(&few);
        memset(&one, 0, sizeof one);
        memset(&many, 0, sizeof many);
        memset(&was, 0, sizeof was);
        memset(&few, 0, sizeof few);
    }
}

// One entity that has all the objects there are: the numbers go far, and next to nothing is there for those between them
PURR_TEST(store_one_run_that_makes_far_more_than_the_others)
{
    enum { MANY = 10000 };
    purr_store stores[2] = {0};
    static uint32_t has[MANY];
    for (uint32_t t = 0; t < 30u; t++) {
        purr_stores_runs_begin(stores, runs_hooks, &runs_part);
        purr_store *const view = purr_stores_run_enter(stores, runs_hooks, &runs_part);
        const uint32_t was = purr_heap_run_enter(31u);
        for (uint32_t i = 0; i < MANY; i++) purr_objects_assign(&view[SLOTS], &slot_desc, &has[i], slot_made(view, i + t));
        purr_stores_run_row(view, runs_hooks, &runs_part);
        purr_heap_run_leave(was);
        purr_stores_run_leave(view, &runs_part);
        purr_stores_runs_end(stores, runs_hooks, &runs_part);
        purr_stores_reclaim(stores, runs_hooks, NULL, 2u, stores);
        PURR_CHECK(stores[SLOTS].live_count == MANY && stores[SLOTS].count <= (16u + 32u * 20u) * 1024u); // (As many again are made before those go)
        PURR_CHECK(chunks_of_its_own(&stores[SLOTS]) <= 16u + 20u);
        if (t == 0u) PURR_CHECK(stores[SLOTS].count <= (16u + 32u * 10u) * 1024u && chunks_of_its_own(&stores[SLOTS]) == 16u + 10u);
        uint32_t wrong = 0u;
        for (uint32_t i = 0; i < MANY; i++) wrong += slot_count_of(&stores[SLOTS], has[i]) != (int32_t)(i + t + 1u);
        PURR_CHECK(wrong == 0u);
    }
    const uint32_t size = purr_objects_packed_size(&stores[SLOTS], &slot_desc);
    PURR_CHECK(size < MANY * 20u + 8192u);
    printf("    %u objects, numbers up to %u, %u chunks of its own, %u bytes packed\n", MANY, stores[SLOTS].count, chunks_of_its_own(&stores[SLOTS]), size);
    for (uint32_t s = 0; s < 2u; s++) purr_objects_free(&stores[s], runs_hooks[s].desc);
}

PURR_TEST(store_cycle_collection_rings_and_large_cycle)
{
    cycle_ctx ctx = {0};

    // 1. Live 2-node ring (A1 <-> A2) + dead 2-node ring (A3 <-> A4 holding Leaf L1) + dead cross-type ring (A5 <-> B1)
    const uint32_t a1 = purr_objects_alloc_owned(&ctx.stores[0], &node_desc);
    const uint32_t a2 = purr_objects_alloc_owned(&ctx.stores[0], &node_desc);
    *(uint32_t *)(void *)purr_objects_write_at(&ctx.stores[0], &node_desc, 0u, 4u, a1) = a2;
    purr_objects_retain(&ctx.stores[0], &node_desc, a2);
    *(uint32_t *)(void *)purr_objects_write_at(&ctx.stores[0], &node_desc, 0u, 4u, a2) = a1;
    purr_objects_retain(&ctx.stores[0], &node_desc, a1);
    purr_objects_release(&ctx.stores[0], &node_desc, a2); // a1 still externally held (rc=2 -> live!)

    const uint32_t a3 = purr_objects_alloc_owned(&ctx.stores[0], &node_desc);
    const uint32_t a4 = purr_objects_alloc_owned(&ctx.stores[0], &node_desc);
    const uint32_t leaf = purr_objects_alloc_owned(&ctx.stores[2], &slot_desc);
    *(uint32_t *)(void *)purr_objects_write_at(&ctx.stores[0], &node_desc, 0u, 4u, a3) = a4;
    purr_objects_retain(&ctx.stores[0], &node_desc, a4);
    *(uint32_t *)(void *)purr_objects_write_at(&ctx.stores[0], &node_desc, 1u, 4u, a3) = leaf;
    *(uint32_t *)(void *)purr_objects_write_at(&ctx.stores[0], &node_desc, 0u, 4u, a4) = a3;
    purr_objects_retain(&ctx.stores[0], &node_desc, a3);
    // Drop both external refs to a3 and a4 -> dead 2-node ring!
    purr_objects_release(&ctx.stores[0], &node_desc, a4);
    purr_objects_release(&ctx.stores[0], &node_desc, a3);

    // Cross-type ring A5 <-> B1
    const uint32_t a5 = purr_objects_alloc_owned(&ctx.stores[0], &node_desc);
    const uint32_t b1 = purr_objects_alloc_owned(&ctx.stores[1], &node_desc);
    *(uint32_t *)(void *)purr_objects_write_at(&ctx.stores[0], &node_desc, 0u, 4u, a5) = 0x80000000u | b1;
    purr_objects_retain(&ctx.stores[1], &node_desc, b1);
    *(uint32_t *)(void *)purr_objects_write_at(&ctx.stores[1], &node_desc, 0u, 4u, b1) = a5;
    purr_objects_retain(&ctx.stores[0], &node_desc, a5);
    purr_objects_release(&ctx.stores[1], &node_desc, b1);
    purr_objects_release(&ctx.stores[0], &node_desc, a5);

    cycle_reclaim_all(&ctx, true);
    // Only live ring (a1, a2) remains; dead ring (a3, a4), its non-cyclic leaf, and cross-type ring (a5, b1) all freed!
    PURR_CHECK(ctx.stores[0].live_count == 2u && ctx.stores[0].count == 2u);
    PURR_CHECK(ctx.stores[1].live_count == 0u && ctx.stores[1].count == 0u);
    PURR_CHECK(ctx.stores[2].live_count == 0u && ctx.stores[2].count == 0u);
    PURR_CHECK(purr_objects_is_alive(&ctx.stores[0], &node_desc, a1));
    PURR_CHECK(purr_objects_is_alive(&ctx.stores[0], &node_desc, a2));

    // 2. 50,000-node ring: must free completely with zero stack overflow!
    const uint32_t ring_n = 50000u;
    uint32_t first = purr_objects_alloc_owned(&ctx.stores[0], &node_desc);
    uint32_t prev = first;
    for (uint32_t i = 1u; i < ring_n; i++) {
        const uint32_t cur = purr_objects_alloc_owned(&ctx.stores[0], &node_desc);
        *(uint32_t *)(void *)purr_objects_write_at(&ctx.stores[0], &node_desc, 0u, 4u, prev) = cur;
        prev = cur;
    }
    *(uint32_t *)(void *)purr_objects_write_at(&ctx.stores[0], &node_desc, 0u, 4u, prev) = first;
    purr_objects_retain(&ctx.stores[0], &node_desc, first);
    purr_objects_release(&ctx.stores[0], &node_desc, first); // Drop sole external handle -> 50k dead ring!
    cycle_reclaim_all(&ctx, true);
    PURR_CHECK(ctx.stores[0].live_count == 2u && ctx.stores[0].count == 2u);

    // Drop the live 2-node ring too -> everything cleanly reaches 0.
    purr_objects_release(&ctx.stores[0], &node_desc, a1);
    cycle_reclaim_all(&ctx, true);
    PURR_CHECK(ctx.stores[0].live_count == 0u && ctx.stores[0].count == 0u);

    purr_objects_free(&ctx.stores[0], &node_desc);
    purr_objects_free(&ctx.stores[1], &node_desc);
    purr_objects_free(&ctx.stores[2], &slot_desc);
}

// A ring of one kind has the last of what has a ring of another: with that gone in between, both go in one look
static const purr_objects_desc inner_desc = {.data_cols = 2u, .col_sizes = node_sizes, .total_cols = 4u, .index = 1u};
static const purr_objects_desc between_desc = {.data_cols = 2u, .col_sizes = node_sizes, .total_cols = 4u, .index = 2u};

static uint32_t *node_at(purr_store *st, const purr_objects_desc *desc, const uint32_t col, const uint32_t id)
{
    return (uint32_t *)(void *)purr_objects_write_at(st, desc, col, 4u, id);
}
static void outer_visit(void *ctx, const uint32_t id, const purr_objects_edge_fn edge, void *cc)
{
    edge(cc, 0u, *node_at((purr_store *)ctx, &node_desc, 0u, id));
}
static void inner_visit(void *ctx, const uint32_t id, const purr_objects_edge_fn edge, void *cc)
{
    edge(cc, 1u, *node_at((purr_store *)ctx + 1, &inner_desc, 0u, id));
}
static void outer_drop(void *ctx, const uint32_t id)
{
    purr_store *const stores = ctx;
    purr_objects_release(&stores[0], &node_desc, *node_at(&stores[0], &node_desc, 0u, id));
    purr_objects_release(&stores[2], &between_desc, *node_at(&stores[0], &node_desc, 1u, id));
}
static void inner_drop(void *ctx, const uint32_t id)
{
    purr_store *const stores = ctx;
    purr_objects_release(&stores[1], &inner_desc, *node_at(&stores[1], &inner_desc, 0u, id));
}
static void between_drop(void *ctx, const uint32_t id)
{
    purr_store *const stores = ctx;
    purr_objects_release(&stores[1], &inner_desc, *node_at(&stores[2], &between_desc, 0u, id));
}

PURR_TEST(store_rings_of_two_kinds)
{
    static const purr_objects_cycle_hooks hooks[3] = {
        {&node_desc, outer_visit, outer_drop, 0, NULL},
        {&inner_desc, inner_visit, inner_drop, 1, NULL},
        {&between_desc, NULL, between_drop, -1, NULL},
    };
    purr_store stores[3] = {{0}};
    const uint32_t outer = purr_objects_alloc_owned(&stores[0], &node_desc), inner = purr_objects_alloc_owned(&stores[1], &inner_desc);
    const uint32_t between = purr_objects_alloc_owned(&stores[2], &between_desc);
    *node_at(&stores[0], &node_desc, 0u, outer) = outer; // (Each ring is one that has itself)
    *node_at(&stores[0], &node_desc, 1u, outer) = between;
    *node_at(&stores[2], &between_desc, 0u, between) = inner;
    *node_at(&stores[1], &inner_desc, 0u, inner) = inner;
    purr_objects_retain(&stores[1], &inner_desc, inner);
    PURR_CHECK(!purr_stores_any_gone(stores, 3u));
    PURR_CHECK(purr_objects_collect_cycles(stores, 3u, hooks, stores));
    PURR_CHECK(!stores[0].live_count && !stores[1].live_count && !stores[2].live_count && !purr_stores_any_gone(stores, 3u));
    for (uint32_t s = 0; s < 3u; s++) purr_objects_free(&stores[s], hooks[s].desc);
}

static uint32_t ring_of(cycle_ctx *ctx, const uint32_t n)
{
    const uint32_t first = purr_objects_alloc_owned(&ctx->stores[0], &node_desc);
    uint32_t prev = first;
    for (uint32_t i = 1u; i < n; i++) {
        const uint32_t cur = purr_objects_alloc_owned(&ctx->stores[0], &node_desc);
        *(uint32_t *)(void *)purr_objects_write_at(&ctx->stores[0], &node_desc, 0u, 4u, prev) = cur;
        prev = cur;
    }
    *(uint32_t *)(void *)purr_objects_write_at(&ctx->stores[0], &node_desc, 0u, 4u, prev) = first;
    purr_objects_retain(&ctx->stores[0], &node_desc, first);
    return first;
}

enum { COPIED_TYPES = 37, COPIED_WORLDS = 3, COPIED_RING = 20 }; // (More than two stores speak for, and not all of the third's)

typedef struct copied_world {
    purr_store stores[COPIED_TYPES];
    uint32_t made[COPIED_TYPES][4]; // (Four objects a type has at most)
} copied_world;

static void copied_has_none(void *ctx, const uint32_t id, const purr_objects_edge_fn edge, void *cc)
{
    (void)ctx, (void)id, (void)edge, (void)cc;
}

static void copied_same(const copied_world *a, const copied_world *b, const purr_objects_desc *const *descs)
{
    static uint8_t bytes[2][4096];
    PURR_CHECK(a->stores[0].stores_clock == b->stores[0].stores_clock);
    for (uint32_t s = 0; s < COPIED_TYPES; s++) {
        const purr_store *const of[2] = {&a->stores[s], &b->stores[s]};
        purr_writer w[2] = {{bytes[0], sizeof bytes[0], 0u, false, false}, {bytes[1], sizeof bytes[1], 0u, false, false}};
        for (uint32_t i = 0; i < 2u; i++) purr_objects_pack(of[i], descs[s], &w[i]);
        PURR_CHECK(!w[0].overflow && w[0].size == w[1].size && !memcmp(bytes[0], bytes[1], w[0].size));
        PURR_CHECK(of[0]->live_count == of[1]->live_count && of[0]->twice == of[1]->twice && of[0]->collect_at == of[1]->collect_at);
        PURR_CHECK(of[0]->zct_count == of[1]->zct_count && of[0]->chunks == of[1]->chunks);
    }
    PURR_CHECK(purr_stores_any_gone(a->stores, COPIED_TYPES) == purr_stores_any_gone(b->stores, COPIED_TYPES));
}

// `to`, which has nothing, is what `from` is, as one who joins gets it
static void copied_from_bytes(copied_world *to, const copied_world *from, const purr_objects_desc *const *descs, const bool changes)
{
    static uint8_t bytes[COPIED_TYPES * 4096];
    purr_writer w = {bytes, sizeof bytes, 0u, false, false};
    purr_delta_writer dw;
    if (changes) purr_delta_begin(&dw, false, NULL, 0u, 1u);
    for (uint32_t t = 0; t < COPIED_TYPES; t++) {
        if (changes) purr_objects_pack_delta(&from->stores[t], NULL, descs[t], &dw);
        else purr_objects_pack(&from->stores[t], descs[t], &w);
    }
    uint32_t size = 0u;
    uint8_t *const sent = changes ? purr_delta_end(&dw, &size) : NULL;
    purr_reader r = {bytes, w.size, 0u, false};
    purr_delta_reader dr;
    uint64_t hash = 0u;
    if (changes) PURR_CHECK(purr_delta_open(&dr, sent, size, false, &hash) && hash == 1u);
    for (uint32_t t = 0; t < COPIED_TYPES; t++) {
        purr_store *const st = &to->stores[t];
        PURR_CHECK(changes ? purr_objects_unpack_delta(st, NULL, descs[t], &dr) : purr_objects_unpack(st, descs[t], &r));
        purr_objects_reset_refs(st, descs[t]);
        for (uint32_t i = 0; i < 4u; i++) if (from->made[t][i]) PURR_CHECK(purr_objects_add_ref_checked(st, descs[t], from->made[t][i]));
        purr_objects_unnamed(st, descs[t]);
    }
    memcpy(to->made, from->made, sizeof to->made);
    free(sent);
}

// Worlds whose types have few objects or none, in any order: each is what a world is that's copied store by store
PURR_TEST(store_a_copy_of_all_goes_by_which_ever_had_an_object)
{
    purr_objects_desc desc[COPIED_TYPES];
    const purr_objects_desc *descs[COPIED_TYPES];
    purr_objects_cycle_hooks hooks[COPIED_TYPES];
    for (uint32_t s = 0; s < COPIED_TYPES; s++) {
        desc[s] = slot_desc;
        desc[s].index = s;
        descs[s] = &desc[s];
        hooks[s] = (purr_objects_cycle_hooks){&desc[s], s == COPIED_RING ? copied_has_none : NULL, NULL, s == COPIED_RING ? 0 : -1, NULL};
    }
    uint32_t turns = 5u, skipped = 0u, emptied = 0u;
    for (uint32_t game = 0; game < 40u; game++) {
        copied_world *const all = calloc(COPIED_WORLDS * 2u, sizeof *all), *const plain = all + COPIED_WORLDS; // (...each beside its like)
        PURR_CHECK(all != NULL);
        for (uint32_t turn = 0; turn < 300u; turn++) {
            const uint32_t at = rolled(&turns, COPIED_WORLDS), what = rolled(&turns, 16u), s = rolled(&turns, game % 2u ? COPIED_TYPES : 6u) * (game % 2u ? 1u : 7u);
            const uint32_t k = rolled(&turns, 4u), from = (at + 1u + rolled(&turns, COPIED_WORLDS - 1u)) % COPIED_WORLDS;
            for (uint32_t side = 0; side < 2u; side++) {
                copied_world *const w = side ? &plain[at] : &all[at], *const other = side ? &plain[from] : &all[from];
                purr_store *const st = &w->stores[s];
                if (what < 4u) { // One's made, and has a place or goes
                    if (w->made[s][k]) continue;
                    const uint32_t id = what ? purr_objects_alloc_owned(st, &desc[s]) : purr_objects_alloc(st, &desc[s]);
                    slot_set(st, id, (int32_t)turn, 1, 1.0f);
                    if (what) w->made[s][k] = id;
                } else if (what < 8u) {
                    if (w->made[s][k]) purr_objects_release(st, &desc[s], w->made[s][k]);
                    w->made[s][k] = 0u;
                } else if (what < 10u) {
                    purr_stores_reclaim(w->stores, hooks, NULL, COPIED_TYPES, w->stores);
                } else if (what == 10u) {
                    w->stores[0].stores_clock = turn;
                } else if (what == 11u && k == 0u) {
                    (void)purr_objects_collect_cycles(w->stores, COPIED_TYPES, hooks, w->stores); // (It says when to look again)
                } else if (what == 12u && k < 3u) { // From bytes, whole or as what changed, or as it started
                    for (uint32_t t = 0; t < COPIED_TYPES; t++) purr_objects_free(&w->stores[t], &desc[t]);
                    memset(w->made, 0, sizeof w->made);
                    if (k) copied_from_bytes(w, other, descs, k == 2u);
                } else if (what > 12u) {
                    for (uint32_t t = 0; side && t < COPIED_TYPES; t++) purr_objects_copy(&w->stores[t], &other->stores[t], &desc[t]);
                    if (!side) {
                        for (uint32_t t = 0; t < COPIED_TYPES; t++) {
                            skipped += !((const uint8_t *)w->stores[t / PURR_STORES_TOLD].told)[t % PURR_STORES_TOLD];
                            emptied += w->stores[t].chunks && !other->stores[t].chunks;
                        }
                        purr_stores_copy(w->stores, other->stores, descs, COPIED_TYPES);
                    }
                    memcpy(w->made, other->made, sizeof w->made);
                }
            }
            copied_same(&all[at], &plain[at], descs);
        }
        for (uint32_t i = 0; i < COPIED_WORLDS * 2u; i++) {
            for (uint32_t s = 0; s < COPIED_TYPES; s++) purr_objects_free(&all[i].stores[s], &desc[s]);
            PURR_CHECK(!(all[i].stores[0].told[0] | all[i].stores[0].told[1] | all[i].stores[1].told[0] | all[i].stores[1].told[1] | all[i].stores[2].told[0]));
        }
        free(all);
    }
    PURR_CHECK(skipped > 1000u && emptied > 100u);
}

PURR_TEST(store_rings_wait_for_growth_and_a_copy_waits_the_same)
{
    // A world that drops a ring of 10 a tick, beside one in use of 1,000: rings are looked for only once the live ones have
    // grown by half, never pile up past that, and a copy packed on the way frees them on the same tick with the same hash
    cycle_ctx a = {0}, b = {0};
    const uint32_t kept = ring_of(&a, 1000u);
    uint32_t most = 0u, passes = 0u, last = 0u;
    for (uint32_t tick = 0; tick < 500u; tick++) {
        purr_objects_release(&a.stores[0], &node_desc, ring_of(&a, 10u));
        cycle_reclaim_all(&a, false);
        if (a.stores[0].live_count < last) passes++;
        last = a.stores[0].live_count;
        if (last > most) most = last;
        if (tick >= 100u) {
            purr_objects_release(&b.stores[0], &node_desc, ring_of(&b, 10u));
            cycle_reclaim_all(&b, false);
        } else if (tick == 99u) {
            static uint8_t bytes[1u << 18];
            purr_writer w = {.data = bytes, .capacity = sizeof bytes};
            purr_objects_pack(&a.stores[0], &node_desc, &w);
            purr_reader r = {.data = bytes, .size = w.size};
            PURR_CHECK(purr_objects_unpack(&b.stores[0], &node_desc, &r));
            purr_objects_reset_refs(&b.stores[0], &node_desc);
            PURR_CHECK(purr_objects_add_ref_checked(&b.stores[0], &node_desc, kept));
            for (uint32_t id = 1u; id <= b.stores[0].count; id++) {
                if (!purr_objects_is_alive(&b.stores[0], &node_desc, id)) continue;
                PURR_CHECK(purr_objects_add_ref_checked(&b.stores[0], &node_desc,
                    *(const uint32_t *)(const void *)purr_objects_read_at(&b.stores[0], 0u, 4u, id)));
            }
        }
        if (tick >= 99u) PURR_CHECK(purr_objects_hash(1u, &a.stores[0], &node_desc) == purr_objects_hash(1u, &b.stores[0], &node_desc));
    }
    PURR_CHECK(most <= 1500u && passes >= 9u && passes <= 11u);
    // Nothing made: nothing is looked through, however many references move
    const uint32_t limit = a.stores[0].collect_at;
    for (uint32_t i = 0; i < 1000u; i++) {
        purr_objects_retain(&a.stores[0], &node_desc, kept);
        purr_objects_release(&a.stores[0], &node_desc, kept);
        cycle_reclaim_all(&a, false);
    }
    PURR_CHECK(a.stores[0].live_count == last && a.stores[0].collect_at == limit);
    // The one in use goes, and the match is small again: so is the limit
    purr_objects_release(&a.stores[0], &node_desc, kept);
    cycle_reclaim_all(&a, true);
    PURR_CHECK(a.stores[0].live_count == 0u && a.stores[0].count == 0u && a.stores[0].collect_at == PURR_STORE_COLLECT_FIRST);
    for (uint32_t s = 0; s < 3u; s++) {
        purr_objects_free(&a.stores[s], s == 2u ? &slot_desc : &node_desc);
        purr_objects_free(&b.stores[s], s == 2u ? &slot_desc : &node_desc);
    }
}

PURR_TEST(store_objects_of_the_confirmed_world)
{
    purr_store shown = {0}, confirmed = {0};
    const uint32_t id = purr_objects_alloc_owned(&shown, &slot_desc);
    slot_set(&shown, id, 1, 20, 0.5f);
    purr_objects_copy(&confirmed, &shown, &slot_desc);
    slot_set(&shown, id, 1, 30, 0.5f);

    const uint32_t there = purr_objects_confirmed(id);
    PURR_CHECK(there != id && purr_objects_same(there, id) && purr_objects_same(there, there) && !purr_objects_same(there, id + 1u));
    PURR_CHECK(purr_objects_confirmed(0u) == 0u && !purr_objects_same(there, 0u) && purr_objects_same(0u, 0u));
    // Nothing of the world that's shown takes it for one of its own: not a read, not a write, not a count
    PURR_CHECK(purr_objects_read_at(&shown, 1u, 4u, there) == NULL && !purr_objects_is_alive(&shown, &slot_desc, there));
    PURR_CHECK(purr_objects_write_at(&shown, &slot_desc, 1u, 4u, there) == NULL);
    const uint64_t before = purr_objects_hash(1u, &shown, &slot_desc);
    purr_objects_retain(&shown, &slot_desc, there);
    purr_objects_release(&shown, &slot_desc, there);
    purr_objects_release(&shown, &slot_desc, there);
    PURR_CHECK(shown.zct_count == 0u && purr_objects_hash(1u, &shown, &slot_desc) == before);
    PURR_CHECK(!purr_objects_add_ref_checked(&shown, &slot_desc, there));
    PURR_CHECK(slot_count_of(&shown, id) == 30 && slot_count_of(&confirmed, there & ~PURR_STORE_CONFIRMED) == 20);
    purr_objects_free(&shown, &slot_desc);
    purr_objects_free(&confirmed, &slot_desc);
}

PURR_TEST(store_objects_of_a_value_are_numbered_once)
{
    const uint64_t mark = purr_scratch_mark();
    purr_object_refs refs = {0};
    PURR_CHECK(purr_object_refs_number(&refs, 0u, 7u) == 1u);
    PURR_CHECK(purr_object_refs_number(&refs, 1u, 7u) == 2u); // Another type's
    PURR_CHECK(purr_object_refs_number(&refs, 0u, 7u) == 1u && refs.count == 2u);
    for (uint32_t i = 0; i < 5000u; i++) PURR_CHECK(purr_object_refs_number(&refs, 2u, i * 1024u + 1u) == i + 3u);
    for (uint32_t i = 0; i < 5000u; i++) PURR_CHECK(purr_object_refs_number(&refs, 2u, i * 1024u + 1u) == i + 3u);
    PURR_CHECK(refs.count == 5002u && refs.done == 0u && refs.items[0].store == 0u && refs.items[0].id == 7u);
    PURR_CHECK(refs.items[5001].store == 2u && refs.items[5001].id == 4999u * 1024u + 1u);
    PURR_CHECK(purr_object_refs_number(&refs, 0u, 7u) == 1u);

    purr_object_refs read = {0};
    for (uint32_t i = 0; i < 100u; i++) purr_object_refs_add(&read, i & 1u, i + 1u);
    PURR_CHECK(read.count == 100u && read.items[99].store == 1u && read.items[99].id == 100u);
    purr_scratch_reset(mark);
}

// purr_between_<Type> of the slots below: what the middle lane was, and `t` of the way from there to what it is
static int slot_blends;
static void slot_between(purr_store *to, const purr_store *before, const purr_store *now, const float t, purr_heaps *had, purr_heaps *has,
                         const bool texts)
{
    (void)had;
    (void)has;
    slot_blends++;
    for (uint32_t c = 0; c < now->chunks; c++) {
        purr_objects_rows rows;
        if (!purr_objects_col_changed(before, now, 1u, c) || !purr_objects_rows_between(&rows, before, now, &slot_desc, c)) continue;
        const int32_t *const was = (const int32_t *)(const void *)before->rcols[1][c];
        int32_t *const is = (int32_t *)(void *)purr_objects_between_col(to, now, &slot_desc, 1u, c);
        PURR_STORE_EACH_ROW(rows, i) is[i] = was[i] + (int32_t)((float)(is[i] - was[i]) * t) + (texts ? 1000 : 0);
    }
}

// What a frame reads of the middle lane, by what a place says
static int32_t slot_read(uint32_t id)
{
    const purr_store *const st = purr_objects_far(&id, 0u);
    return st ? slot_count_of(st, id) : -1;
}

PURR_TEST(store_objects_a_frame_shows_between_two_ticks)
{
    static const purr_objects_desc *const descs[1] = {&slot_desc};
    static const purr_between_fn betweens[1] = {slot_between};
    const uint64_t mark = purr_scratch_mark();
    purr_store before = {0}, now = {0};
    const uint32_t stays = purr_objects_alloc_owned(&now, &slot_desc), goes = purr_objects_alloc_owned(&now, &slot_desc);
    slot_set(&now, stays, 1, 10, 0.f);
    slot_set(&now, goes, 1, 20, 0.f);
    slot_key(&now, stays, 1u);
    slot_key(&now, goes, 2u);
    purr_objects_copy(&before, &now, &slot_desc);

    slot_set(&now, stays, 1, 14, 0.f);
    purr_objects_release(&now, &slot_desc, goes);
    purr_objects_reclaim(&now, &slot_desc, NULL, NULL);
    const uint32_t next = purr_objects_alloc_owned(&now, &slot_desc), made = purr_objects_alloc_owned(&now, &slot_desc);
    PURR_CHECK(next == goes); // At the number of one there was
    slot_set(&now, next, 3, 40, 0.f);
    slot_set(&now, made, 7, 80, 0.f);
    slot_key(&now, next, 3u);
    slot_key(&now, made, 4u);

    purr_objects_rows rows;
    PURR_CHECK(purr_objects_rows_between(&rows, &before, &now, &slot_desc, 0u));
    PURR_CHECK(rows.at[0] == (1u << (stays - 1u) | 1u << (next - 1u)));
    PURR_CHECK(purr_objects_col_changed(&before, &now, 1u, 0u));

    // Which of the ticks and worlds a frame reads an object in goes by what the place that has it says
    purr_store shown[1] = {now};
    slot_between(shown, &before, &now, 0.5f, NULL, NULL, false);
    PURR_CHECK(slot_count_of(&shown[0], made) == 80 && slot_count_of(&now, stays) == 14); // The match has its own values
    uint32_t id = purr_objects_gliding(stays);
    PURR_CHECK(id != stays && id > now.count && purr_objects_gliding(0u) == 0u && purr_objects_same(id, stays) && !purr_objects_same(id, next));
    PURR_CHECK(purr_objects_same(purr_objects_confirmed(id), stays) && purr_objects_itself(id) == stays && purr_objects_kept(id, false) == id);
    purr_stores_use(&now);
    PURR_CHECK(purr_objects_far(&id, 0u) == &now && id == stays); // No frame runs
    PURR_CHECK(purr_objects_swap(stays, next, 0u) == next);
    purr_gliding frame;
    purr_gliding_begin(&frame, descs, betweens);
    frame.worlds[0] = (purr_gliding_world){.stores = shown, .before = &before, .now = &now, .t = 0.5f};
    frame.worlds[1] = (purr_gliding_world){.stores = &before, .now = &before};
    id = purr_objects_gliding(stays);
    PURR_CHECK(purr_objects_far(&id, 0u) == &shown[0] && id == stays && slot_count_of(&shown[0], id) == 12);
    PURR_CHECK(purr_objects_far(&id, 0u) == NULL && id == stays); // It says neither
    PURR_CHECK(slot_read(purr_objects_gliding(next)) == 30);      // Another object at that number: the place's all the same
    id = purr_objects_confirmed(purr_objects_gliding(stays));
    PURR_CHECK(purr_objects_far(&id, 0u) == &before && id == stays);
    purr_stores_use_confirmed(&before);
    id = purr_objects_confirmed(stays);
    PURR_CHECK(purr_objects_far(&id, 0u) == &before && id == stays);

    // A place that has another one than the tick before
    const uint32_t swapped = purr_objects_glide(stays, made, 0u), emptied = purr_objects_glide(stays, 0u, 0u), filled = purr_objects_glide(0u, made, 0u);
    PURR_CHECK(purr_objects_glide(made, made, 0u) == purr_objects_gliding(made) && purr_objects_glide(0u, 0u, 0u) == 0u);
    PURR_CHECK(swapped != emptied && swapped != filled && emptied && purr_objects_glide(stays, made, 0u) == swapped); // Told once
    slot_blends = 0;
    PURR_CHECK(slot_read(swapped) == 45 && slot_read(emptied) == 5 && slot_read(filled) == 40);
    PURR_CHECK(slot_read(swapped) == 45 && slot_blends == 3); // ...and made once
    id = swapped;
    const purr_store *const row = purr_objects_far(&id, 0u);
    PURR_CHECK(*(const int32_t *)(const void *)purr_objects_read_at(row, 0u, 4u, id) == 7); // What doesn't blend is as it is
    PURR_CHECK(*(const int32_t *)purr_objects_text_between(swapped, 0u, 1u) == 1045);
    PURR_CHECK(*(const int32_t *)purr_objects_text_between(purr_objects_gliding(stays), 0u, 1u) == 1012);
    PURR_CHECK(!purr_objects_text_between(purr_objects_gliding(made), 0u, 1u) && !purr_objects_text_between(stays, 0u, 1u)); // It wasn't there before
    // It's the one it has now, for whatever asks which, and for a place that lasts longer than the frame
    PURR_CHECK(purr_objects_same(swapped, made) && purr_objects_same(filled, swapped) && !purr_objects_same(swapped, stays));
    PURR_CHECK(purr_objects_itself(swapped) == made && purr_objects_itself(purr_objects_confirmed(swapped)) == purr_objects_confirmed(made));
    PURR_CHECK(purr_objects_kept(swapped, false) == purr_objects_gliding(made) && purr_objects_kept(emptied, true) == 0u && purr_objects_itself(emptied) == 0u);
    PURR_CHECK(purr_objects_kept(purr_objects_confirmed(swapped), false) == purr_objects_confirmed(purr_objects_gliding(made)));
    purr_object_refs refs = {0};
    PURR_CHECK(purr_object_refs_number(&refs, 0u, made) == 1u && purr_object_refs_number(&refs, 0u, purr_objects_gliding(made)) == 1u);
    PURR_CHECK(purr_object_refs_number(&refs, 0u, swapped) == 1u && purr_object_refs_number(&refs, 0u, stays) == 2u);

    // As many as there are places
    uint32_t told[500];
    for (uint32_t i = 0; i < 500u; i++) told[i] = purr_objects_swap(i + 100u, i % 2u ? made : stays, 0u);
    for (uint32_t i = 0; i < 500u; i++) {
        PURR_CHECK(purr_objects_itself(told[i]) == (i % 2u ? made : stays) && purr_objects_swap(i + 100u, i % 2u ? made : stays, 0u) == told[i]);
        PURR_CHECK(i == 0u || told[i] != told[i - 1u]);
    }
    PURR_CHECK(slot_read(swapped) == 45);

    // A frame inside it, for another world, has its own
    purr_gliding other;
    purr_gliding_begin(&other, descs, betweens);
    other.worlds[0] = other.worlds[1] = (purr_gliding_world){.stores = &now, .now = &now}; // Nothing to come from
    PURR_CHECK(slot_read(purr_objects_glide(stays, made, 0u)) == 80);
    purr_gliding_end(&other);
    PURR_CHECK(purr_glides == &frame && slot_read(swapped) == 45);

    // What a place of this machine's own keeps is that object alone, by its key: never on its way
    // from the one that had its number, nor what it holds
    static const purr_objects_desc *const told_descs[1] = {&keyed_slot_desc};
    purr_gliding_begin(&other, told_descs, betweens);
    other.worlds[0] = frame.worlds[0];
    const uint32_t kept = purr_objects_kept(purr_objects_gliding(next), true), same = purr_objects_kept(purr_objects_gliding(stays), true);
    PURR_CHECK(purr_objects_kept(kept, true) == kept && purr_objects_itself(kept) == next && purr_objects_same(kept, next) && !purr_objects_same(kept, same));
    PURR_CHECK(slot_read(kept) == 40 && slot_read(same) == 12 && slot_read(purr_objects_gliding(next)) == 30);
    PURR_CHECK(slot_read(purr_objects_kept(purr_objects_glide(stays, made, 0u), true)) == 80);
    PURR_CHECK(purr_objects_along(kept, 0u) == (PURR_STORE_GLIDES | PURR_STORE_KEPT) && purr_objects_along(same, 0u) == PURR_STORE_GLIDES);
    PURR_CHECK(!purr_objects_text_between(kept, 0u, 1u) && *(const int32_t *)purr_objects_text_between(same, 0u, 1u) == 1012);
    purr_gliding_end(&other);
    PURR_CHECK(slot_read(kept) == 40 && slot_read(same) == 14); // One of a type that doesn't say when can only be in one that's new
    purr_gliding_end(&frame);
    PURR_CHECK(!purr_glides);
    purr_stores_use_confirmed(NULL);
    purr_stores_use(NULL);
    purr_objects_free(&now, &slot_desc);
    purr_objects_free(&before, &slot_desc);
    purr_scratch_reset(mark);
}

PURR_TEST(store_objects_of_this_machine_beside_the_matchs)
{
    static const purr_objects_desc desc = {.data_cols = 4u, .col_sizes = slot_sizes, .total_cols = 6u}, *const descs[1] = {&desc};
    purr_store match[1] = {0}, mine[1] = {0}, beside[1];
    purr_heaps heap = {0}, local = {0};
    const uint32_t first = purr_objects_alloc_owned(&match[0], &desc);
    slot_set(&match[0], first, 1, 10, 0.f);
    const uint32_t made = purr_objects_alloc_owned(&mine[0], &desc);
    slot_set(&mine[0], made, 2, 20, 0.f);
    PURR_CHECK(made == first); // The same number, in another store
    const uint32_t hash = (uint32_t)purr_objects_hash(1u, &match[0], &desc);

    purr_stores_beside(beside, match, mine, descs, 1u);
    uint32_t id = first;
    PURR_CHECK(purr_objects_of(&beside[0], &id) == &beside[0] && id == first);
    PURR_CHECK(slot_count_of(&beside[0], id) == 10);
    id = made | PURR_STORE_LOCAL;
    PURR_CHECK(!purr_objects_same(first, id));
    PURR_CHECK(purr_objects_of(&beside[0], &id) == &mine[0] && id == made && slot_count_of(&mine[0], id) == 20);
    id = made | PURR_STORE_LOCAL; // In the match's own there's none of those
    PURR_CHECK(purr_objects_of(&match[0], &id) == &match[0] && id == 0u);

    PURR_CHECK(purr_objects_where(first) == PURR_IN_MATCH && purr_objects_where(made | PURR_STORE_LOCAL) == PURR_IN_LOCAL);
    PURR_CHECK(purr_objects_holds(PURR_IN_MATCH, first) && !purr_objects_holds(PURR_IN_LOCAL, first));
    PURR_CHECK(purr_objects_holds(PURR_IN_LOCAL, made | PURR_STORE_LOCAL) && !purr_objects_holds(PURR_IN_SCRATCH, made | PURR_STORE_LOCAL));
    PURR_CHECK(!purr_objects_holds(PURR_IN_MATCH, 0u) && !purr_objects_holds(PURR_IN_LOCAL, purr_objects_confirmed(first)));

    // An input's code, meanwhile: nothing of either
    purr_stores_use(beside);
    purr_text_use(&heap, &local);
    purr_stores_alone alone;
    purr_stores_alone_begin(&alone, 1u, descs, true);
    PURR_CHECK(purr_active_stores[0].count == 0u && purr_active_stores[0].local != &mine[0]);
    PURR_CHECK(purr_world_heaps[PURR_IN_MATCH] == &heap && purr_world_heaps[PURR_IN_LOCAL] == &alone.heap);
    PURR_CHECK(purr_objects_alloc(purr_active_stores[0].local, &desc) == 1u);
    purr_text text = {0};
    purr_text_set(&text, purr_str_from_cstr("words of its own, too many of them to be kept in the place itself"), PURR_IN_LOCAL);
    purr_stores_alone_end(&alone);
    PURR_CHECK(purr_active_stores == beside && purr_world_heaps[PURR_IN_LOCAL] == &local);

    PURR_CHECK(slot_count_of(&mine[0], made) == 20 && (uint32_t)purr_objects_hash(1u, &match[0], &desc) == hash);
    purr_stores_use(NULL);
    purr_text_use(NULL, NULL);
    purr_objects_free(&match[0], &desc);
    purr_objects_free(&mine[0], &desc);
    purr_heaps_free(&heap);
    purr_heaps_free(&local);
}

static int store_said;

static void store_hears(const int kind, const char *text, const char *file, const int line)
{
    (void)text;
    store_said += kind == PURR_DEBUG_ERROR && file && line == 7;
}

// The match's objects a machine keeps: two places of its own have `kept`, one has `other`, and each is told apart from
// whatever has its number later
PURR_TEST(store_the_matchs_objects_this_machine_keeps)
{
    static const purr_objects_desc *const descs[1] = {&keyed_slot_desc};
    const purr_objects_desc desc = keyed_slot_desc;
    purr_store match[1] = {0}, mine[1] = {0}, beside[1], heard[1] = {0};
    const uint32_t kept = purr_objects_alloc_owned(&match[0], &desc), other = purr_objects_alloc_owned(&match[0], &desc);
    slot_set(&match[0], kept, 10, 1, 0.f);
    slot_set(&match[0], other, 20, 1, 0.f);
    slot_key(&match[0], kept, 11u);
    slot_key(&match[0], other, 12u);
    purr_stores_beside(beside, match, mine, descs, 1u);
    purr_stores_use(beside);
    PURR_CHECK(purr_objects_borrows(PURR_IN_LOCAL, kept) && !purr_objects_borrows(PURR_IN_MATCH, kept) && !purr_objects_borrows(PURR_IN_SCRATCH, kept));
    PURR_CHECK(!purr_objects_borrows(PURR_IN_LOCAL, 1u | PURR_STORE_LOCAL) && !purr_objects_borrows(PURR_IN_LOCAL, 0u));

    uint32_t a = kept, b = kept, c = other;
    purr_objects_lend(&beside[0], &desc, a);
    purr_objects_lend(&beside[0], &desc, b);
    purr_objects_lend(&beside[0], &desc, c);
    PURR_CHECK(!purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));
    PURR_CHECK(!purr_objects_let_go(&mine[0], &a) && a == kept);

    // A build that has nothing of the confirmed world: what another one's places have of it is the match's own from then on
    uint32_t sure = other | PURR_STORE_CONFIRMED;
    purr_objects_lend(&beside[0], &desc, sure);
    PURR_CHECK(!purr_objects_lent_check(&mine[0], &match[0], &match[0], &desc)); // (One that has, where it's the match)
    PURR_CHECK(purr_objects_lent_check(&mine[0], &match[0], NULL, &desc) && purr_objects_let_go(&mine[0], &sure) && !purr_objects_let_go(&mine[0], &c));
    purr_objects_lent_end(&mine[0]);
    PURR_CHECK(sure == other && !purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));
    purr_objects_give_back(&beside[0], sure);

    // It goes, and another gets its number: the places that had it say so, and the other one's don't
    purr_objects_release_now(&match[0], &desc, kept);
    PURR_REQUIRE(purr_objects_alloc_owned(&match[0], &desc) == kept);
    slot_set(&match[0], kept, 90, 5, 0.f);
    slot_key(&match[0], kept, 15u);
    PURR_CHECK(purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));
    PURR_CHECK(purr_objects_let_go(&mine[0], &a) && purr_objects_let_go(&mine[0], &b) && !purr_objects_let_go(&mine[0], &c));
    purr_objects_lent_end(&mine[0]);
    PURR_CHECK(a & PURR_STORE_PAST && a == b && c == other);
    PURR_CHECK(!purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));
    purr_stores_beside(beside, match, mine, descs, 1u);

    // An event has a copy of that one, of the other, and of one with its number now
    const uint32_t copies[3] = {purr_objects_alloc_raw(&heard[0], &desc, false), purr_objects_alloc_raw(&heard[0], &desc, false), purr_objects_alloc_raw(&heard[0], &desc, false)};
    slot_set(&heard[0], copies[0], 11, 1, 0.f);
    purr_objects_copy_of(&heard[0], copies[0], kept, 11u);
    purr_objects_copy_of(&heard[0], copies[1], other, 12u);
    purr_objects_copy_of(&heard[0], copies[2], kept, 15u);
    beside[0].heard = &heard[0];
    uint32_t old = copies[0] | PURR_STORE_HEARD, still = copies[1] | PURR_STORE_HEARD, new = copies[2] | PURR_STORE_HEARD;
    const purr_store *const st = &beside[0];
    PURR_CHECK(purr_objects_alike(st, &desc, old, a) && !purr_objects_alike(st, &desc, old, kept) && !purr_objects_alike(st, &desc, old, new));
    PURR_CHECK(purr_objects_alike(st, &desc, still, c) && purr_objects_alike(st, &desc, new, kept) && !purr_objects_alike(st, &desc, a, kept));
    PURR_CHECK(!purr_objects_alike(st, &desc, still, 0u) && !purr_objects_alike(st, &desc, still, other | PURR_STORE_LOCAL));
    PURR_CHECK(purr_objects_key(st, &desc, old) == purr_objects_key(st, &desc, a) && purr_objects_key(st, &desc, still) == purr_objects_key(st, &desc, c));
    PURR_CHECK(purr_objects_key(st, &desc, kept | PURR_STORE_LOCAL) != purr_objects_key(st, &desc, kept));

    // Kept as its handlers run, each is the match's own from then on, where there still is one
    uint32_t idx = old - 1u;
    const purr_store *const in = purr_objects_beside(st, &idx, &desc, false);
    PURR_REQUIRE(in == &heard[0] && idx == copies[0] - 1u);
    purr_objects_lend(&beside[0], &desc, old);
    purr_objects_lend(&beside[0], &desc, still);
    PURR_CHECK(purr_objects_lent_heard(&beside[0], &desc));
    PURR_CHECK(purr_objects_let_go(&mine[0], &old) && purr_objects_let_go(&mine[0], &still) && !purr_objects_let_go(&mine[0], &c));
    purr_objects_lent_end(&mine[0]);
    beside[0].heard = NULL;
    PURR_CHECK(old & PURR_STORE_PAST && still == other);
    PURR_CHECK(purr_objects_alike(st, &desc, old, a) && !purr_objects_alike(st, &desc, old, kept));
    purr_objects_give_back(&beside[0], c);
    purr_objects_release_now(&match[0], &desc, other); // `still` has it yet
    PURR_CHECK(purr_objects_lent_check(&mine[0], &match[0], NULL, &desc) && purr_objects_let_go(&mine[0], &still));
    purr_objects_lent_end(&mine[0]);

    // What can't be done with one is said, once for each code and type
    static const purr_objects_code code = {.what = "view 'Test'", .file = "test.purr", .line = 7};
    purr_objects_runs = &code;
    purr_debug_log_to(store_hears);
    idx = a - 1u;
    for (int i = 0; i < 3; i++) PURR_CHECK(!purr_objects_beside(st, &idx, &desc, false));
    PURR_CHECK(store_said == 1);
    for (int i = 0; i < 3; i++) purr_objects_refused(&desc);
    PURR_CHECK(store_said == 2);
    purr_debug_log_to(NULL);
    purr_objects_runs = NULL;

    // Many of them, kept and given back as code runs
    for (uint32_t i = 0; i < 300u; i++) PURR_REQUIRE(purr_objects_alloc_owned(&match[0], &desc));
    for (uint32_t id = 1u; id <= match[0].count; id++) slot_set(&match[0], id, (int)id, (int)id, 0.f), slot_key(&match[0], id, 1000u + id);
    purr_stores_beside(beside, match, mine, descs, 1u);
    for (uint32_t id = 1u; id <= match[0].count; id++) purr_objects_lend(&beside[0], &desc, id);
    for (uint32_t id = 1u; id <= match[0].count; id++) if (id % 3u) purr_objects_give_back(&beside[0], id);
    for (uint32_t id = 6u; id <= match[0].count; id += 6u) purr_objects_release_now(&match[0], &desc, id);
    PURR_CHECK(purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));
    for (uint32_t id = 1u; id <= match[0].count; id++) {
        uint32_t place = id;
        const bool gone = purr_objects_let_go(&mine[0], &place);
        if (id % 3u == 0u) PURR_CHECK(gone == (id % 6u == 0u) && (gone ? (place & PURR_STORE_PAST) != 0u : place == id));
    }
    purr_objects_lent_end(&mine[0]);
    PURR_CHECK(!purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));

    // Once the match has them again they're found, at whatever numbers it has them
    for (uint32_t id = 6u; id <= match[0].count; id += 6u) {
        const uint32_t back = purr_objects_alloc_owned(&match[0], &desc);
        PURR_REQUIRE(back);
        slot_key(&match[0], back, 1000u + (match[0].count / 6u * 6u + 6u - id));
    }
    PURR_CHECK(purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));
    uint32_t found = 0u, elsewhere = 0u;
    for (uint32_t n = 1u; n <= mine[0].past; n++) {
        uint32_t place = PURR_STORE_PAST | n;
        if (!purr_objects_let_go(&mine[0], &place)) continue;
        PURR_CHECK(!(place & PURR_STORE_PAST) && place <= match[0].count);
        found++;
        elsewhere += place % 6u != 0u || place != match[0].count / 6u * 6u + 6u - place;
    }
    purr_objects_lent_end(&mine[0]);
    PURR_CHECK(found == match[0].count / 6u && elsewhere);
    PURR_CHECK(!purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));

    // Those that are gone as the match ends never are
    for (uint32_t id = 6u; id <= match[0].count; id += 6u) purr_objects_release_now(&match[0], &desc, id);
    PURR_CHECK(purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));
    purr_objects_lent_end(&mine[0]);
    purr_store same[1] = {0};
    for (uint32_t id = 1u; id <= match[0].count; id++) slot_key(&same[0], purr_objects_alloc_owned(&same[0], &desc), 1000u + id);
    PURR_CHECK(purr_objects_lent_check(&mine[0], NULL, NULL, &desc)); // (The ones it still had go with it)
    purr_objects_lent_end(&mine[0]);
    PURR_CHECK(!purr_objects_lent_check(&mine[0], &same[0], NULL, &desc));
    purr_objects_free(&same[0], &desc);

    purr_stores_use(NULL);
    purr_objects_free(&match[0], &desc);
    purr_objects_free(&mine[0], &desc);
    purr_objects_free(&heard[0], &desc);
}

static uint32_t keyed_one(purr_store *st, const purr_objects_desc *desc, const uint64_t key, const int32_t value)
{
    const uint32_t id = purr_objects_alloc_owned(st, desc);
    memcpy(purr_objects_write_at(st, desc, 0u, 4u, id), &value, sizeof value);
    memcpy(purr_objects_write_at(st, desc, 1u, 8u, id), &key, sizeof key);
    return id;
}

// In a match that hides things an object is said by its key, which is the same where another machine has it at another
// number: what this machine keeps goes on with it there, and a frame shows no object between it and another at its number
PURR_TEST(store_objects_said_by_their_keys)
{
    static const uint32_t sizes[2] = {4u, 8u};
    static const purr_objects_desc desc = {.data_cols = 2u, .col_sizes = sizes, .total_cols = 4u, .name = "Slot", .key = 2u};
    static const purr_objects_desc *const descs[2] = {&desc, &desc};
    const uint64_t low = 7u, high = UINT64_C(7) << 32; // (Alike in how they're found in a table)

    purr_store two[2] = {0};
    const uint32_t first = keyed_one(&two[0], &desc, low, 1), second = keyed_one(&two[1], &desc, high, 2);
    purr_object_keys keys = {0};
    PURR_CHECK(purr_object_keys_find(&keys, low, 0u) == 0u);
    purr_object_keys_of(&keys, two, descs, 2u);
    PURR_CHECK(purr_object_keys_find(&keys, low, 0u) == first && purr_object_keys_find(&keys, high, 1u) == second);
    PURR_CHECK(!purr_object_keys_find(&keys, low, 1u) && !purr_object_keys_find(&keys, high, 0u)); // Of another type
    PURR_CHECK(!purr_object_keys_find(&keys, 8u, 0u) && !purr_object_keys_find(&keys, 0u, 0u));
    for (uint32_t i = 1; i <= 500u; i++) purr_object_keys_add(&keys, UINT64_C(1000) * i, i & 1u, i);
    for (uint32_t i = 1; i <= 500u; i++) PURR_CHECK(purr_object_keys_find(&keys, UINT64_C(1000) * i, i & 1u) == i);
    PURR_CHECK(purr_object_keys_find(&keys, low, 0u) == first && purr_object_keys_find(&keys, high, 1u) == second);
    purr_object_keys_free(&keys);
    PURR_CHECK(!keys.keys && !keys.count);

    // This machine keeps two of the match's. Then its world is another, with one of them at the other's number
    purr_store match[1] = {0}, next[1] = {0}, mine[1] = {0}, beside[1];
    uint32_t a = keyed_one(&match[0], &desc, 100u, 1), b = keyed_one(&match[0], &desc, 200u, 2);
    purr_stores_beside(beside, match, mine, descs, 1u);
    purr_stores_use(beside);
    purr_objects_lend(&beside[0], &desc, a);
    purr_objects_lend(&beside[0], &desc, b);
    PURR_CHECK(!purr_objects_lent_check(&mine[0], &match[0], NULL, &desc));
    const uint32_t moved = keyed_one(&next[0], &desc, 200u, 2), other = keyed_one(&next[0], &desc, 300u, 3);
    PURR_CHECK(moved == a && other == b);
    PURR_CHECK(purr_objects_lent_check(&mine[0], &next[0], NULL, &desc));
    PURR_CHECK(purr_objects_let_go(&mine[0], &a) && purr_objects_let_go(&mine[0], &b));
    purr_objects_lent_end(&mine[0]);
    PURR_CHECK(a & PURR_STORE_PAST && b == moved);
    purr_stores_beside(beside, next, mine, descs, 1u);
    PURR_CHECK(purr_objects_alike(&beside[0], &desc, b, moved) && !purr_objects_alike(&beside[0], &desc, a, moved));
    PURR_CHECK(!purr_objects_lent_check(&mine[0], &next[0], NULL, &desc));
    PURR_CHECK(purr_objects_key(&beside[0], &desc, moved) != purr_objects_key(&beside[0], &desc, other));
    purr_stores_use(NULL);

    purr_objects_free(&two[0], &desc);
    purr_objects_free(&two[1], &desc);
    purr_objects_free(&match[0], &desc);
    purr_objects_free(&next[0], &desc);
    purr_objects_free(&mine[0], &desc);
}

static char heard_text[256];

static void hear_text(const int kind, const char *text, const char *file, const int line)
{
    (void)file;
    if (kind == PURR_DEBUG_ERROR) snprintf(heard_text, sizeof heard_text, "%s:%d", text, line);
}

// What this machine's code did with an object of the match's that it can't is said in two sentences: what, and what to do
PURR_TEST(store_says_what_local_code_did_wrong)
{
    static const purr_objects_desc unit = {.name = "Unit"}, item = {.name = "Item"};
    const purr_objects_code code = {.what = "view 'Show'", .file = "a.purr", .line = 7};
    purr_debug_log_to(hear_text);
    purr_objects_missed(3u, &item);
    PURR_CHECK(strcmp(heard_text, "This machine's code read an Item where there's no match. Read it in a view.:0") == 0);
    purr_objects_missed(PURR_STORE_PAST | 3u, &unit);
    PURR_CHECK(strcmp(heard_text, "This machine's code kept a Unit that the match no longer has. Keep a copy instead.:0") == 0);
    purr_objects_refused(&unit);
    PURR_CHECK(strcmp(heard_text, "This machine's code changed a Unit of the match's. Do it in a system.:0") == 0);
    purr_objects_runs = &code;
    purr_objects_missed(3u, &slot_desc);
    PURR_CHECK(strcmp(heard_text, "view 'Show' read an object where there's no match. Read it in a view.:7") == 0);
    purr_objects_runs = NULL;
    purr_debug_log_to(NULL);
}
