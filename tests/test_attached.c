#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "purr/attached.h"
#include "purr_test.h"

// What's kept for another world's entities: the entity, an int and a float.
typedef struct kept {
    int32_t baked;
    float timer;
} kept;

static const uint32_t sizes[] = {sizeof(purr_entity), sizeof(kept)};
static const purr_columns columns = {2, 4, sizes};

static kept *value(purr_attached *a, const purr_entity e)
{
    const uint32_t row = purr_attached_find(a, &columns, e);
    return row == PURR_ATTACHED_NONE ? NULL : purr_attached_cell(a, &columns, row);
}

static void keep(purr_attached *a, const purr_entity e, const int32_t baked)
{
    kept *v = purr_attached_cell(a, &columns, purr_attached_add(a, &columns, e));
    v->baked = baked;
}

// Rows added this way leave the others' cells where they are, over more than one chunk, and after the table was empty again.
PURR_TEST(attached_add_still_leaves_cells_where_they_are)
{
    purr_attached a = {0};
    for (int round = 0; round < 2; round++) {
        kept *at[40];
        for (uint32_t i = 0; i < 40u; i++) {
            at[i] = purr_attached_cell(&a, &columns, purr_attached_add_still(&a, &columns, (purr_entity){1, 100u + i}));
            at[i]->baked = (int32_t)i;
        }
        for (uint32_t i = 0; i < 40u; i++) {
            PURR_CHECK(value(&a, (purr_entity){1, 100u + i}) == at[i]);
            PURR_CHECK(at[i]->baked == (int32_t)i);
        }
        for (uint32_t i = 0; i < 40u; i++) purr_attached_remove(&a, &columns, purr_attached_find(&a, &columns, (purr_entity){1, 100u + i}));
    }
    purr_attached_free(&a, &columns);
}

// Whether a view's rows each have a row here (purr_attached_kept_all), over more rows than one of its tasks takes: yes
// when each has; no when one has none, wherever in the rows it is.
typedef struct view_row {
    purr_entity entity;
    float x;
} view_row;

PURR_TEST(attached_kept_all_says_whether_every_row_has_one)
{
    enum { N = 10000 };
    purr_attached a = {0};
    view_row *rows = calloc(N, sizeof *rows);
    PURR_REQUIRE(rows != NULL);
    for (uint32_t i = 0; i < N; i++) {
        rows[i] = (view_row){{1, 100u + i}, 0.0f};
        purr_attached_add(&a, &columns, rows[i].entity);
    }
#define KEPT(n) purr_attached_kept_all(&a, &columns, rows, sizeof *rows, offsetof(view_row, entity), (n))
    PURR_CHECK(KEPT(N));
    PURR_CHECK(KEPT(0u));
    PURR_CHECK(KEPT(17u));
    const uint32_t at[] = {0u, 4095u, 4096u, N - 1u};
    for (uint32_t k = 0; k < sizeof at / sizeof at[0]; k++) {
        const uint32_t i = at[k];
        const view_row was = rows[i];
        rows[i].entity = (purr_entity){2, 7u}; // One nothing is kept for
        PURR_CHECK(!KEPT(N));
        rows[i] = was;
    }
    PURR_CHECK(KEPT(N));
    purr_attached_remove(&a, &columns, purr_attached_find(&a, &columns, rows[N / 2].entity));
    PURR_CHECK(!KEPT(N));
#undef KEPT
    free(rows);
    purr_attached_free(&a, &columns);
}

PURR_TEST(attached_finds_rows_by_entity)
{
    purr_attached a = {0};
    PURR_CHECK(purr_attached_find(&a, &columns, (purr_entity){3, 1}) == PURR_ATTACHED_NONE);
    for (uint32_t i = 1; i <= 100; i++) keep(&a, (purr_entity){i * 7u, 1}, (int32_t)i);
    PURR_CHECK(a.rows.count == 100);
    for (uint32_t i = 1; i <= 100; i++) {
        const kept *v = value(&a, (purr_entity){i * 7u, 1});
        PURR_REQUIRE(v);
        PURR_CHECK(v->baked == (int32_t)i && v->timer == 0.0f);
    }
    PURR_CHECK(!value(&a, (purr_entity){8, 1}));   // Nothing kept for it
    PURR_CHECK(!value(&a, (purr_entity){7, 3}));   // Another entity in its slot
    PURR_CHECK(!value(&a, (purr_entity){9000, 1})); // Past every index it has
    PURR_CHECK(!value(&a, (purr_entity){0, 0}));
    purr_attached_free(&a, &columns);
    PURR_CHECK(a.rows.count == 0 && !a.index);
}

// A lookup first tries the row this thread last found and the next one, in
// whichever table (purr_attached_find). Asked in every order of two tables
// whose rows differ, with rows removed between, it gives each entity's own
// row or none, never a row another entity has.
static uint32_t row_by_scan(const purr_attached *a, const purr_entity e)
{
    for (uint32_t row = 0; row < a->rows.count; row++) {
        if (purr_entity_equal(purr_attached_entity(a, &columns, row), e)) return row;
    }
    return PURR_ATTACHED_NONE;
}

PURR_TEST(attached_row_guesses_give_only_the_entitys_own_row)
{
    purr_attached a = {0}, b = {0};
    purr_entity all[90];
    for (uint32_t i = 0; i < 90; i++) all[i] = (purr_entity){1u + i * 3u, 5u};
    for (uint32_t i = 0; i < 60; i++) keep(&a, all[i], (int32_t)i);
    for (uint32_t i = 89; i >= 30; i--) keep(&b, all[i], (int32_t)i); // The other way round, and other entities
    uint32_t wrong = 0, found = 0;
    for (uint32_t pass = 0; pass < 6; pass++) {
        const uint32_t step = pass == 2 ? 2u : pass == 3 ? 7u : pass == 4 ? 37u : 1u;
        for (uint32_t n = 0; n < 90; n++) {
            const uint32_t i = pass == 1 ? 89u - n : n * step % 90u;
            const purr_attached *first = (n + pass) % 2u ? &a : &b, *second = first == &a ? &b : &a;
            const uint32_t one = purr_attached_find(first, &columns, all[i]), two = purr_attached_find(second, &columns, all[i]);
            wrong += one != row_by_scan(first, all[i]) || two != row_by_scan(second, all[i]);
            wrong += purr_attached_find(first, &columns, all[i]) != one; // Asked again, from its own row
            found += one != PURR_ATTACHED_NONE;
        }
        // Rows go between passes: the last one moves into each gap
        if (a.rows.count > 8) purr_attached_remove(&a, &columns, pass * 5u);
        if (b.rows.count > 8) purr_attached_remove(&b, &columns, b.rows.count - 1u - pass);
    }
    PURR_CHECK(wrong == 0u);
    PURR_CHECK(found > 90u);
    PURR_CHECK(purr_attached_find(&a, &columns, (purr_entity){0, 0}) == PURR_ATTACHED_NONE);
    purr_attached empty = {0};
    PURR_CHECK(purr_attached_find(&empty, &columns, all[3]) == PURR_ATTACHED_NONE);
    purr_attached_free(&b, &columns);
    purr_attached_free(&a, &columns);
}

// Asked before a lookup of an entity that most likely has no row: never no for
// one that has, whatever was added and removed, and no for nearly all the rest,
// also once as many rows have gone as were ever added.
PURR_TEST(attached_may_have_is_never_no_for_an_entity_with_a_row)
{
    purr_attached a = {0};
    PURR_CHECK(!purr_attached_may_have(&a, (purr_entity){1, 1}));
    uint32_t missed = 0;
    for (uint32_t i = 0; i < 20000; i++) {
        keep(&a, (purr_entity){5u, i}, (int32_t)i);
        if (a.rows.count > 100) purr_attached_remove(&a, &columns, i * 7u % a.rows.count);
        if (i % 97u) continue;
        for (uint32_t row = 0; row < a.rows.count; row++) missed += !purr_attached_may_have(&a, purr_attached_entity(&a, &columns, row));
    }
    PURR_CHECK(missed == 0u);
    PURR_CHECK(a.rows.count == 100);
    uint32_t maybe = 0;
    for (uint32_t i = 0; i < 10000; i++) maybe += purr_attached_may_have(&a, (purr_entity){6u, i});
    PURR_CHECK(maybe < 1000u);
    purr_attached_free(&a, &columns);
    PURR_CHECK(!purr_attached_may_have(&a, (purr_entity){5, 19999}));
}

PURR_TEST(attached_remove_moves_the_last_row_in)
{
    purr_attached a = {0};
    for (uint32_t i = 0; i < 40; i++) keep(&a, (purr_entity){i, 1}, (int32_t)i);
    // From the middle, the end and the start, until none is left
    for (uint32_t i = 0; i < 40; i += 3) {
        purr_attached_remove(&a, &columns, purr_attached_find(&a, &columns, (purr_entity){i, 1}));
    }
    for (uint32_t i = 0; i < 40; i++) {
        const kept *v = value(&a, (purr_entity){i, 1});
        if (i % 3 == 0) {
            PURR_CHECK(!v);
        } else {
            PURR_REQUIRE(v);
            PURR_CHECK(v->baked == (int32_t)i);
        }
    }
    PURR_CHECK(a.rows.count == 26);
    while (a.rows.count) purr_attached_remove(&a, &columns, a.rows.count / 2u);
    for (uint32_t i = 0; i < 40; i++) PURR_CHECK(!value(&a, (purr_entity){i, 1}));
    keep(&a, (purr_entity){5, 3}, 55); // And it takes rows again
    PURR_CHECK(value(&a, (purr_entity){5, 3})->baked == 55);
    purr_attached_free(&a, &columns);
}

// The world views draw and the last one the server confirmed can each have
// another entity in one slot: both keep their rows.
PURR_TEST(attached_keeps_distinct_logical_keys_with_common_birth)
{
    purr_attached a = {0};
    keep(&a, (purr_entity){4, 1}, 10);
    keep(&a, (purr_entity){9, 1}, 90);
    keep(&a, (purr_entity){4, 3}, 30);
    keep(&a, (purr_entity){4, 5}, 50);
    PURR_CHECK(value(&a, (purr_entity){4, 1})->baked == 10);
    PURR_CHECK(value(&a, (purr_entity){4, 3})->baked == 30);
    PURR_CHECK(value(&a, (purr_entity){4, 5})->baked == 50);
    PURR_CHECK(!value(&a, (purr_entity){4, 7}));

    // The one its index finds goes: another takes its place
    purr_attached_remove(&a, &columns, purr_attached_find(&a, &columns, (purr_entity){4, 1}));
    PURR_CHECK(!value(&a, (purr_entity){4, 1}));
    PURR_CHECK(value(&a, (purr_entity){4, 3})->baked == 30);
    PURR_CHECK(value(&a, (purr_entity){4, 5})->baked == 50);
    PURR_CHECK(value(&a, (purr_entity){9, 1})->baked == 90);


    // One of the others goes, then a row before them, which moves them
    purr_attached_remove(&a, &columns, purr_attached_find(&a, &columns, (purr_entity){4, 3}));
    PURR_CHECK(!value(&a, (purr_entity){4, 3}));
    keep(&a, (purr_entity){4, 7}, 70);
    purr_attached_remove(&a, &columns, purr_attached_find(&a, &columns, (purr_entity){9, 1}));
    PURR_CHECK(value(&a, (purr_entity){4, 5})->baked == 50);
    PURR_CHECK(value(&a, (purr_entity){4, 7})->baked == 70);
    PURR_CHECK(a.rows.count == 2);
    purr_attached_free(&a, &columns);
}

PURR_TEST(attached_packs_and_unpacks)
{
    purr_attached a = {0};
    for (uint32_t i = 0; i < 50; i++) keep(&a, (purr_entity){i * 3u, 1}, (int32_t)i);
    keep(&a, (purr_entity){6, 3}, 600);
    const uint32_t size = purr_attached_packed_size(&a, &columns);
    uint8_t *bytes = malloc(size);
    purr_writer w = {bytes, size, 0, false, false};
    purr_attached_pack(&a, &columns, &w);
    PURR_CHECK(w.size == size && !w.overflow);

    purr_attached b = {0};
    purr_reader r = {bytes, size, 0, false};
    PURR_REQUIRE(purr_attached_unpack(&b, &columns, &r));
    PURR_CHECK(r.at == size && b.rows.count == 51);
    for (uint32_t i = 0; i < 50; i++) PURR_CHECK(value(&b, (purr_entity){i * 3u, 1})->baked == (int32_t)i);
    PURR_CHECK(value(&b, (purr_entity){6, 3})->baked == 600);

    // Two rows of one entity aren't its rows
    memcpy(bytes + 4 + sizeof(purr_entity), bytes + 4, sizeof(purr_entity));
    purr_attached c = {0};
    purr_reader again = {bytes, size, 0, false};
    PURR_CHECK(!purr_attached_unpack(&c, &columns, &again));
    PURR_CHECK(c.rows.count == 0);

    free(bytes);
    purr_attached_free(&a, &columns);
    purr_attached_free(&b, &columns);
}

PURR_TEST(attached_full_keys_do_not_size_the_index)
{
    purr_attached a = {0};
    const purr_entity x = {UINT64_MAX, UINT64_MAX};
    const purr_entity y = {UINT64_MAX, UINT64_MAX - 1u};
    const purr_entity z = {UINT64_MAX - 1u, UINT64_MAX};
    keep(&a, x, 11);
    keep(&a, y, 22);
    keep(&a, z, 33);
    PURR_CHECK(a.indexed == 16u);
    PURR_CHECK(value(&a, x)->baked == 11);
    PURR_CHECK(value(&a, y)->baked == 22);
    PURR_CHECK(value(&a, z)->baked == 33);
    purr_attached_remove(&a, &columns, purr_attached_find(&a, &columns, y));
    PURR_CHECK(!value(&a, y));
    PURR_CHECK(value(&a, x)->baked == 11 && value(&a, z)->baked == 33);
    purr_attached_free(&a, &columns);
}
