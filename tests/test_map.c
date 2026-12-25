#include <string.h>

#include "purr/map.h"
#include "purr/text.h"
#include "purr_test.h"

// Maps as generated code uses them (see purr/map.h): an entry of a signed order,
// an int key and an int value, in a world's heap and in the scratch area.

typedef struct map_world {
    purr_map scores;
    purr_heaps heap;
} map_world;

static map_world world;

typedef struct entry {
    int64_t live;
    int32_t key;
    int32_t value;
} entry;

static uint32_t hash_int(const void *key)
{
    return purr_map_hash_bytes(key, sizeof(int32_t));
}

static bool equal_int(const void *key, const void *probe)
{
    return *(const int32_t *)key == *(const int32_t *)probe;
}

static const purr_map_kind kind = {sizeof(entry), offsetof(entry, key), hash_int, hash_int, equal_int};

static uint32_t hash_collision(const void *key)
{
    (void)key;
    return 4090u;
}

static const purr_map_kind collision_kind = {sizeof(entry), offsetof(entry, key), hash_collision, hash_collision, equal_int};

static void start(void)
{
    purr_heaps_free(&world.heap);
    memset(&world, 0, sizeof world);
    purr_text_use(&world.heap, NULL);
}

static void put(purr_map *m, const int32_t key, const int32_t value, const uint32_t where)
{
    bool added;
    entry *e = purr_map_insert(m, &kind, &key, where, &added);
    PURR_REQUIRE(e != NULL);
    if (added) e->key = key;
    e->value = value;
}

static int32_t get(const purr_map m, const int32_t key)
{
    const int32_t i = purr_map_find(m, &kind, &key);
    if (i < 0) return -1;
    const entry *e = purr_map_entry(m, i, &kind);
    return e->value;
}

static bool remove_key(purr_map *m, const int32_t key, const uint32_t where)
{
    const int32_t i = purr_map_find(*m, &kind, &key);
    if (i < 0) return false;
    purr_map_erase(m, &kind, i, where);
    return true;
}

PURR_TEST(map_keys_find_their_values_in_a_world)
{
    start();
    for (int32_t i = 0; i < 1000; i++) put(&world.scores, i * 7, i, PURR_IN_MATCH);
    PURR_CHECK(purr_map_count(world.scores) == 1000);
    for (int32_t i = 0; i < 1000; i++) PURR_CHECK(get(world.scores, i * 7) == i);
    PURR_CHECK(get(world.scores, 1) == -1 && get(world.scores, -7) == -1);
    put(&world.scores, 14, 99, PURR_IN_MATCH);
    PURR_CHECK(get(world.scores, 14) == 99 && purr_map_count(world.scores) == 1000);
    purr_heaps_free(&world.heap);
}

// Keys up to 16 bytes are hashed by purr_map_hash_bytes' own steps, which
// have to be purr_hash's exactly: where a key lands decides the index's bytes,
// which worlds hash, pack and send.
PURR_TEST(map_key_hash_is_purr_hash_at_every_size)
{
    uint8_t bytes[40];
    for (uint32_t round = 0; round < 64u; round++) {
        for (uint32_t i = 0; i < sizeof bytes; i++) bytes[i] = (uint8_t)(round * 37u + i * 101u + (i >> 2) * round);
        for (uint32_t size = 0; size <= sizeof bytes; size++) {
            const uint64_t h = purr_hash(bytes, size);
            PURR_CHECK(purr_map_hash_bytes(bytes, size) == (uint32_t)(h ^ h >> 32));
        }
    }
    const int32_t key = -123456789;
    const uint64_t h = purr_hash(&key, sizeof key);
    PURR_CHECK(purr_map_hash_bytes(&key, sizeof key) == (uint32_t)(h ^ h >> 32));
}

PURR_TEST(map_collision_probes_cross_chunks_and_wrap_without_changing_snapshots)
{
    start();
    for (int32_t key = 0; key < 1100; key++) {
        bool added;
        entry *e = purr_map_insert(&world.scores, &collision_kind, &key, PURR_IN_MATCH, &added);
        PURR_REQUIRE(e != NULL && added);
        e->key = key;
        e->value = key * 3;
    }
    purr_heaps snapshot = {0};
    purr_heaps_copy(&snapshot, &world.heap);
    const purr_map kept = world.scores;
    const uint64_t before = purr_heaps_hash(0, &snapshot);
    for (int32_t key = 0; key < 1100; key += 7) {
        const int32_t at = purr_map_find(world.scores, &collision_kind, &key);
        PURR_REQUIRE(at == key);
        purr_map_erase(&world.scores, &collision_kind, at, PURR_IN_MATCH);
    }
    for (int32_t key = 0; key <= 1100; key++) {
        const int32_t at = purr_map_find(world.scores, &collision_kind, &key);
        PURR_CHECK(at == (key == 1100 || key % 7 == 0 ? -1 : key));
    }
    purr_text_use(&snapshot, NULL);
    for (int32_t key = 0; key < 1100; key++) {
        const int32_t at = purr_map_find(kept, &collision_kind, &key);
        PURR_REQUIRE(at == key);
        const entry *e = purr_map_entry(kept, at, &collision_kind);
        PURR_CHECK(e->value == key * 3);
    }
    PURR_CHECK(purr_heaps_hash(0, &snapshot) == before);
    purr_text_use(NULL, NULL);
    purr_heaps_free(&snapshot);
    purr_heaps_free(&world.heap);
}

PURR_TEST(map_entries_keep_the_order_keys_were_added_in)
{
    start();
    static const int32_t keys[] = {50, 3, 999, -4, 12};
    for (size_t i = 0; i < 5; i++) put(&world.scores, keys[i], (int32_t)i, PURR_IN_MATCH);
    int seen = 0;
    for (int32_t i = 0; i < purr_map_entries(world.scores); i++) {
        const entry *e = purr_map_entry(world.scores, i, &kind);
        if (!purr_map_live(e)) continue;
        PURR_CHECK(e->key == keys[seen]);
        seen++;
    }
    PURR_CHECK(seen == 5);
    purr_heaps_free(&world.heap);
}

PURR_TEST(map_removing_keeps_the_rest_and_packs_once_mostly_dead)
{
    start();
    for (int32_t i = 0; i < 100; i++) put(&world.scores, i, i * 2, PURR_IN_MATCH);
    for (int32_t i = 0; i < 100; i += 2) PURR_CHECK(remove_key(&world.scores, i, PURR_IN_MATCH));
    PURR_CHECK(!remove_key(&world.scores, 0, PURR_IN_MATCH));
    PURR_CHECK(purr_map_count(world.scores) == 50);
    for (int32_t i = 0; i < 100; i++) PURR_CHECK(get(world.scores, i) == (i % 2 ? i * 2 : -1));
    PURR_CHECK(purr_map_entries(world.scores) == 100);
    for (int32_t i = 1; i < 60; i += 2) remove_key(&world.scores, i, PURR_IN_MATCH);
    put(&world.scores, 1000, 1, PURR_IN_MATCH);
    PURR_CHECK(purr_map_entries(world.scores) == 21 && purr_map_count(world.scores) == 21);
    for (int32_t i = 61; i < 100; i += 2) PURR_CHECK(get(world.scores, i) == i * 2);
    PURR_CHECK(get(world.scores, 1000) == 1);
    int32_t last = -1;
    for (int32_t i = 0; i < purr_map_entries(world.scores); i++) {
        const entry *e = purr_map_entry(world.scores, i, &kind);
        PURR_CHECK(purr_map_live(e) && e->key > last);
        last = e->key;
    }
    purr_heaps_free(&world.heap);
}

PURR_TEST(map_the_same_steps_give_the_same_bytes)
{
    map_world a = {0};
    map_world b = {0};
    for (int round = 0; round < 2; round++) {
        map_world *w = round ? &b : &a;
        purr_text_use(&w->heap, NULL);
        for (int32_t i = 0; i < 300; i++) put(&w->scores, i * 31 % 97, i, PURR_IN_MATCH);
        for (int32_t i = 0; i < 300; i += 3) remove_key(&w->scores, i * 31 % 97, PURR_IN_MATCH);
        for (int32_t i = 0; i < 40; i++) put(&w->scores, 1000 + i, i, PURR_IN_MATCH);
    }
    PURR_CHECK(memcmp(&a.scores, &b.scores, sizeof a.scores) == 0);
    PURR_CHECK(purr_heaps_hash(0, &a.heap) == purr_heaps_hash(0, &b.heap));
    purr_heaps_free(&a.heap);
    purr_heaps_free(&b.heap);
    start();
}

PURR_TEST(map_copies_and_assignment_dont_share)
{
    start();
    for (int32_t i = 0; i < 20; i++) put(&world.scores, i, i, PURR_IN_MATCH);
    purr_map copy = purr_map_copy(world.scores, &kind);
    put(&copy, 5, 500, PURR_IN_SCRATCH);
    put(&copy, 100, 1, PURR_IN_SCRATCH);
    PURR_CHECK(get(copy, 5) == 500 && get(copy, 100) == 1 && purr_map_count(copy) == 21);
    PURR_CHECK(get(world.scores, 5) == 5 && get(world.scores, 100) == -1);
    purr_map other = {0};
    purr_map_set(&other, copy, &kind, PURR_IN_MATCH);
    PURR_CHECK(get(other, 100) == 1 && purr_map_count(other) == 21);
    remove_key(&other, 100, PURR_IN_MATCH);
    PURR_CHECK(get(copy, 100) == 1);
    purr_map_clear(&other, &kind);
    PURR_CHECK(purr_map_count(other) == 0 && get(other, 5) == -1);
    put(&other, 7, 7, PURR_IN_MATCH);
    PURR_CHECK(get(other, 7) == 7 && purr_map_count(other) == 1);
    purr_map_release(&other, PURR_IN_MATCH);
    purr_scratch_free();
    purr_heaps_free(&world.heap);
}

PURR_TEST(map_iteration_reaches_survivors_and_additions_after_compaction)
{
    start();
    for (int32_t key = 0; key < 20; key++) put(&world.scores, key, key, PURR_IN_MATCH);
    for (int32_t key = 0; key < 12; key++) remove_key(&world.scores, key, PURR_IN_MATCH);
    int64_t order = 0;
    int32_t next = 0;
    int32_t at = purr_map_next(world.scores, &kind, &order, &next);
    PURR_REQUIRE(at == 12);
    PURR_CHECK(remove_key(&world.scores, 12, PURR_IN_MATCH));
    put(&world.scores, 40, 400, PURR_IN_MATCH);
    PURR_CHECK(purr_map_entries(world.scores) == 8);
    static const int32_t want[] = {13, 14, 15, 16, 17, 18, 19, 40};
    for (size_t i = 0; i < sizeof want / sizeof *want; i++) {
        at = purr_map_next(world.scores, &kind, &order, &next);
        PURR_REQUIRE(at >= 0);
        const entry *e = purr_map_entry(world.scores, at, &kind);
        PURR_CHECK(e->key == want[i]);
    }
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == -1);
    purr_heaps_free(&world.heap);
}

PURR_TEST(map_iteration_keeps_a_removed_cursor_and_skips_removed_entries)
{
    start();
    for (int32_t key = 0; key < 10; key++) put(&world.scores, key, key, PURR_IN_MATCH);
    int64_t order = 0;
    int32_t next = 0;
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == 0);
    remove_key(&world.scores, 0, PURR_IN_MATCH);
    remove_key(&world.scores, 1, PURR_IN_MATCH);
    remove_key(&world.scores, 7, PURR_IN_MATCH);
    put(&world.scores, 11, 11, PURR_IN_MATCH);
    static const int32_t want[] = {2, 3, 4, 5, 6, 8, 9, 11};
    for (size_t i = 0; i < sizeof want / sizeof *want; i++) {
        const int32_t at = purr_map_next(world.scores, &kind, &order, &next);
        PURR_REQUIRE(at >= 0);
        const entry *e = purr_map_entry(world.scores, at, &kind);
        PURR_CHECK(e->key == want[i]);
    }
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == -1);
    const entry *dead = purr_map_entry(world.scores, 0, &kind);
    PURR_CHECK(dead->live == -1 && dead->key == 0 && dead->value == 0);
    purr_heaps_free(&world.heap);
}

PURR_TEST(map_iteration_survives_clear_copies_and_assignment)
{
    start();
    for (int32_t key = 0; key < 3; key++) put(&world.scores, key, key, PURR_IN_MATCH);
    int64_t order = 0;
    int32_t next = 0;
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == 0);
    purr_map_clear(&world.scores, &kind);
    put(&world.scores, 4, 4, PURR_IN_MATCH);
    put(&world.scores, 5, 5, PURR_IN_MATCH);
    PURR_CHECK(world.scores.last_order == 5);
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == 0);
    purr_map copy = purr_map_copy(world.scores, &kind);
    purr_map other = {0};
    purr_map_set(&other, copy, &kind, PURR_IN_MATCH);
    put(&other, 6, 6, PURR_IN_MATCH);
    PURR_CHECK(other.last_order == 6 && copy.last_order == 5);
    PURR_CHECK(purr_map_next(other, &kind, &order, &next) == 1);
    PURR_CHECK(purr_map_next(other, &kind, &order, &next) == 2 && order == 6);
    PURR_CHECK(purr_map_next(other, &kind, &order, &next) == -1);
    purr_map_release(&other, PURR_IN_MATCH);
    purr_scratch_free();
    purr_heaps_free(&world.heap);
}

PURR_TEST(map_orders_are_wide_and_keep_their_limits_when_removed)
{
    start();
    world.scores.last_order = (int64_t)UINT32_MAX + 3;
    put(&world.scores, 1, 10, PURR_IN_MATCH);
    put(&world.scores, 2, 20, PURR_IN_MATCH);
    int64_t order = 0;
    int32_t next = 0;
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == 0 && order == (int64_t)UINT32_MAX + 4);
    remove_key(&world.scores, 1, PURR_IN_MATCH);
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == 1 && order == (int64_t)UINT32_MAX + 5);
    purr_map_clear(&world.scores, &kind);
    world.scores.last_order = INT64_MAX - 2;
    put(&world.scores, 3, 30, PURR_IN_MATCH);
    put(&world.scores, 4, 40, PURR_IN_MATCH);
    put(&world.scores, 4, 400, PURR_IN_MATCH);
    order = 0;
    next = 0;
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == 0 && order == INT64_MAX - 1);
    remove_key(&world.scores, 3, PURR_IN_MATCH);
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == 1 && order == INT64_MAX);
    remove_key(&world.scores, 4, PURR_IN_MATCH);
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == -1);
    // A corrupt packed header's magnitude must not overflow signed arithmetic.
    entry *bad = purr_map_entry_mut(world.scores, 1, &kind);
    bad->live = INT64_MIN;
    next = 99;
    PURR_CHECK(purr_map_next(world.scores, &kind, &order, &next) == -1);
    purr_heaps_free(&world.heap);
}

PURR_TEST(map_cursor_reads_change_no_map_heap_or_scratch_state)
{
    start();
    for (int32_t key = 0; key < 100; key++) put(&world.scores, key, key, PURR_IN_MATCH);
    for (int32_t key = 0; key < 50; key++) remove_key(&world.scores, key, PURR_IN_MATCH);
    const purr_map before = world.scores;
    const uint64_t hash = purr_heaps_hash(0, &world.heap);
    const uint64_t mark = purr_scratch_mark();
    int64_t order = 0;
    int32_t next = 0, seen = 0;
    while (purr_map_next(world.scores, &kind, &order, &next) >= 0) seen++;
    PURR_CHECK(seen == 50 && memcmp(&before, &world.scores, sizeof before) == 0);
    PURR_CHECK(hash == purr_heaps_hash(0, &world.heap) && mark == purr_scratch_mark());
    purr_heaps_free(&world.heap);
}
