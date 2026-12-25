#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#include "entity_order_test.h"

enum { COUNT = 2051, MOST = COUNT + 17 };
typedef struct expected_item {
    Item value;
    purr_entity key;
    bool needed, blocked;
} expected_item;
typedef struct model {
    expected_item items[MOST];
    int rows[MOST], seen[MOST];
    int count, next, seen_count, bias;
} model;

static purr_world world, kept;
static bool pooled;

static void alone(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    pooled = true;
    work(context, 0);
}
static const purr_jobs eight = {.threads = 8, .run = alone};

#define HOLE (-1) // A row an entity left (purr_table_remove)

#define CHUNK_ROWS 2048 // Item's chunks (arch_shift)

// The lowest hole an entity left in the last chunk, which a new row fills, or -1.
static int lowest_hole(const model *m)
{
    for (int row = m->count ? (m->count - 1) / CHUNK_ROWS * CHUNK_ROWS : 0; row < m->count; row++) {
        if (m->rows[row] == HOLE) return row;
    }
    return -1;
}

static void model_birth(model *m, const int ordinal, const bool last)
{
    PURR_REQUIRE(ordinal < MOST && m->count < MOST);
    const int hole = lowest_hole(m);
    if (hole >= 0) m->rows[hole] = ordinal; // It fills the last chunk's lowest hole
    else m->rows[m->count++] = ordinal;
    m->items[ordinal] = (expected_item){
        .value = {.ordinal = ordinal, .value = (float)ordinal * 0.03125f + 1.0f, .other = -0.5f, .small = 9,
                  .spare = {1.0f, -2.0f, 3.0f}},
        .needed = (ordinal + m->bias) % 97 == 0 || last,
        .blocked = (ordinal + m->bias) % 191 == 0,
    };
}

static void remember_keys(const purr_world *w, model *m)
{
    for (uint32_t slot = 0; slot < w->entities.next_unused; slot++) {
        const purr_entity entity = purr_entity_in_slot(&w->entities, slot);
        if (!purr_has_Item(w, entity)) continue;
        const int ordinal = purr_get_Item(w, entity).ordinal;
        PURR_REQUIRE(ordinal >= 0 && ordinal < MOST);
        m->items[ordinal].key = entity;
    }
}

static void init(purr_world *w, model *m, const int bias)
{
    memset(m, 0, sizeof *m);
    m->bias = bias;
    m->next = COUNT;
    purr_world_init(w, 1.0f / 64.0f);
    w->Rules.bias = bias;
    purr_world_tick(w);
    for (int i = 0; i < COUNT; i++) model_birth(m, i, i == COUNT - 1);
    remember_keys(w, m);
}

static void model_tick(model *m, const int mode)
{
    m->seen_count = 0;
    for (int row = 0; row < m->count; row++) {
        if (m->rows[row] == HOLE) continue;
        expected_item *e = &m->items[m->rows[row]];
        if (!e->needed || e->blocked) continue;
        e->value.value = (e->value.value + 0.125f) * 0.5f;
        e->value.other -= e->value.value * 0.25f;
        e->value.visits++;
        e->value.small = (uint8_t)(e->value.small + 19u);
        m->seen[m->seen_count++] = e->value.ordinal;
    }
    entity_order_value ordered[MOST];
    for (int i = 0; i < m->seen_count; i++) {
        const int ordinal = m->seen[i];
        ordered[i] = (entity_order_value){m->items[ordinal].key, ordinal};
    }
    qsort(ordered, (size_t)m->seen_count, sizeof *ordered, entity_order_compare);
    for (int i = 0; i < m->seen_count; i++) m->seen[i] = ordered[i].value;
    for (int row = 0; row < m->count; row++) {
        if (m->rows[row] == HOLE) continue;
        expected_item *e = &m->items[m->rows[row]];
        if (mode == 1 || mode == 6) {
            const int offset = mode == 6 ? 41 : 0;
            e->needed = (e->value.ordinal + m->bias + offset) % 97 == 0;
            e->blocked = (e->value.ordinal + m->bias + offset) % 191 == 0;
        }
        if (mode == 2) { e->needed = true; e->blocked = false; }
        if (mode == 3) e->needed = false;
    }
    if (mode == 4) {
        // Commands apply in logical-key order. Retain the independent physical
        // hole model, including trimming the final run of holes.
        entity_order_value gone[] = {{m->items[1].key, 1}, {m->items[1023].key, 1023},
                                     {m->items[2048].key, 2048}};
        qsort(gone, sizeof gone / sizeof *gone, sizeof *gone, entity_order_compare);
        for (size_t g = 0; g < sizeof gone / sizeof *gone; g++) {
            for (int row = 0; row < m->count; row++) {
                if (m->rows[row] != gone[g].value) continue;
                m->rows[row] = HOLE;
                while (m->count && m->rows[m->count - 1] == HOLE) m->count--;
                break;
            }
        }
    }
    if (mode == 5) {
        for (int i = 0; i < 17; i++) model_birth(m, m->next++, i == 16);
    }
}

static void check_world(const purr_world *w, const model *m)
{
    PURR_REQUIRE(w->arch0_Item.count == (uint32_t)m->count);
    PURR_REQUIRE(purr_list_count(w->Rules.seen) == m->seen_count);
    for (int i = 0; i < m->seen_count; i++) {
        const int32_t *seen = purr_list_at(w->Rules.seen, i, sizeof *seen);
        PURR_REQUIRE(seen && *seen == m->seen[i]);
    }
    for (int row = 0; row < m->count; row++) {
        PURR_REQUIRE(PURR_ROW_GONE(w, arch0_Item, (uint32_t)row) == (m->rows[row] == HOLE));
        if (m->rows[row] == HOLE) continue;
        const Item got = PURR_AT(w, arch0_Item, Item, (uint32_t)row);
        const expected_item *e = &m->items[m->rows[row]];
        const purr_entity entity = PURR_ENTITY_AT(w, arch0_Item, (uint32_t)row);
        PURR_REQUIRE(got.ordinal == e->value.ordinal && got.visits == e->value.visits && got.small == e->value.small);
        PURR_REQUIRE(memcmp(&got.value, &e->value.value, sizeof got.value) == 0);
        PURR_REQUIRE(memcmp(&got.other, &e->value.other, sizeof got.other) == 0);
        PURR_REQUIRE(memcmp(&got.spare, &e->value.spare, sizeof got.spare) == 0);
        PURR_REQUIRE(purr_has_Needed(w, entity) == e->needed && purr_has_Blocked(w, entity) == e->blocked);
    }
}

static uint8_t *pack(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size);
    PURR_CHECK(bytes != NULL);
    if (!bytes) return NULL;
    const bool wrote = purr_world_pack(w, bytes, *size) == *size;
    PURR_CHECK(wrote);
    if (!wrote) { free(bytes); return NULL; }
    struct purr_rows_cache *cache = (struct purr_rows_cache *)(uintptr_t)1;
    memcpy(&cache, bytes + offsetof(purr_world, purr_rows_cache), sizeof cache);
    PURR_CHECK(cache == NULL);
    return bytes;
}

static void cold_and_warm_pack_same(const purr_world *warm)
{
    purr_world cold = {0};
    purr_world_copy(&cold, warm);
    PURR_REQUIRE(cold.purr_rows_cache == NULL && warm->purr_rows_cache != NULL);
    PURR_REQUIRE(purr_world_hash(&cold) == purr_world_hash(warm));
    uint32_t warm_size, cold_size;
    uint8_t *warm_bytes = pack(warm, &warm_size), *cold_bytes = pack(&cold, &cold_size);
    PURR_REQUIRE(warm_bytes && cold_bytes);
    PURR_REQUIRE(warm_size == cold_size && memcmp(warm_bytes, cold_bytes, warm_size) == 0);
    free(cold_bytes);
    free(warm_bytes);
    purr_world_free(&cold);
}

enum { STEPS = 18 };
static void play(const bool snapshot, const purr_jobs *jobs, uint64_t hashes[STEPS])
{
    static const int modes[STEPS] = {0, 0, 4, 0, 5, 0, 1, 0, 2, 0, 3, 0, 6, 0, 2, 0, 1, 0};
    model *m = calloc(1, sizeof *m);
    PURR_REQUIRE(m);
    init(&world, m, 0);
    for (int step = 0; step < STEPS; step++) {
        world.Rules.mode = modes[step];
        uint64_t before = 0;
        if (snapshot) {
            purr_world_copy(&kept, &world);
            before = purr_world_hash(&kept);
        }
        model_tick(m, modes[step]);
        purr_world_tick_on(&world, jobs);
        remember_keys(&world, m);
        check_world(&world, m);
        hashes[step] = purr_world_hash(&world);
        if (snapshot) PURR_REQUIRE(purr_world_hash(&kept) == before);
        if (step == 1) cold_and_warm_pack_same(&world);
        if (step == 7) {
            uint32_t size;
            uint8_t *bytes = pack(&world, &size);
            PURR_REQUIRE(bytes);
            PURR_REQUIRE(world.purr_rows_cache != NULL);
            PURR_REQUIRE(purr_world_unpack(&world, bytes, size));
            PURR_REQUIRE(world.purr_rows_cache == NULL && purr_world_hash(&world) == hashes[step]);
            free(bytes);
        }
    }
    purr_world_free(&world);
    purr_world_free(&kept);
    PURR_REQUIRE(world.purr_rows_cache == NULL && kept.purr_rows_cache == NULL);
    free(m);
}

PURR_TEST(sparse_cache_keeps_dynamic_membership_rows_math_and_snapshots)
{
    uint64_t baseline[STEPS], shared[STEPS], pieces[STEPS];
    play(false, NULL, baseline);
    play(true, NULL, shared);
    play(true, &eight, pieces);
    PURR_REQUIRE(pooled);
    for (int step = 0; step < STEPS; step++) {
        PURR_REQUIRE(shared[step] == baseline[step] && pieces[step] == baseline[step]);
    }
}

PURR_TEST(sparse_cache_world_copy_and_restore_keep_ownership_separate)
{
    purr_world a = {0}, b = {0};
    model *ma = calloc(1, sizeof *ma), *mb = calloc(1, sizeof *mb);
    PURR_REQUIRE(ma && mb);
    init(&a, ma, 0);
    init(&b, mb, 11);
    for (int tick = 0; tick < 2; tick++) {
        model_tick(ma, 0); purr_world_tick(&a); check_world(&a, ma);
        model_tick(mb, 0); purr_world_tick(&b); check_world(&b, mb);
    }
    struct purr_rows_cache *const owned = b.purr_rows_cache;
    PURR_REQUIRE(owned && a.purr_rows_cache && owned != a.purr_rows_cache);
    purr_world_copy(&b, &a);
    *mb = *ma;
    PURR_REQUIRE(b.purr_rows_cache == owned && purr_world_hash(&b) == purr_world_hash(&a));
    model_tick(mb, 0); purr_world_tick(&b); check_world(&b, mb);
    uint32_t size;
    uint8_t *bytes = pack(&a, &size);
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_world_unpack(&b, bytes, size));
    *mb = *ma;
    PURR_REQUIRE(b.purr_rows_cache == NULL);
    model_tick(mb, 0); purr_world_tick_on(&b, &eight); check_world(&b, mb);
    free(bytes);
    purr_world_free(&a);
    purr_world_free(&b);
    free(ma);
    free(mb);
}

PURR_TEST(sparse_cache_unpack_never_owns_a_received_pointer)
{
    model *m = calloc(1, sizeof *m);
    PURR_REQUIRE(m);
    init(&world, m, 0);
    purr_world_tick(&world);
    uint32_t size;
    uint8_t *bytes = pack(&world, &size);
    PURR_REQUIRE(bytes);
    struct purr_rows_cache *const hostile = (struct purr_rows_cache *)(uintptr_t)1;
    memcpy(bytes + offsetof(purr_world, purr_rows_cache), &hostile, sizeof hostile);
    // Both valid and rejected complete raw headers must clear the untrusted
    // pointer before any reader can fail and call world_free.
    purr_world loaded = {0};
    PURR_REQUIRE(purr_world_unpack(&loaded, bytes, size));
    PURR_REQUIRE(loaded.purr_rows_cache == NULL && purr_world_hash(&loaded) == purr_world_hash(&world));
    purr_world_free(&loaded);
    PURR_REQUIRE(!purr_world_unpack(&loaded, bytes, (uint32_t)sizeof loaded));
    PURR_REQUIRE(loaded.purr_rows_cache == NULL);
    purr_world_free(&loaded);
    purr_world_free(&world);
    free(bytes);
    free(m);
}
