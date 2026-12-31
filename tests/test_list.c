#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "purr/list.h"
#include "purr/text.h"
#include "purr_test.h"

typedef struct list_world {
    purr_list scores;
    purr_list other;
    purr_heaps heap;
} list_world;

static list_world world;

static void start(void)
{
    purr_heaps_free(&world.heap);
    memset(&world, 0, sizeof world);
    purr_text_use(&world.heap, NULL);
}

static void add(purr_list *l, const int32_t v, const uint32_t where)
{
    int32_t *slot = purr_list_add(l, sizeof v, where);
    if (slot) *slot = v;
}

static int32_t at(const purr_list l, const int32_t i)
{
    const int32_t *p = purr_list_at(l, i, sizeof(int32_t));
    return p ? *p : -999;
}

// ---------------------------------------------------------------------------
// A sort by a key gives the order the comparison alone gives

typedef struct keyed_row {
    float key;
    int32_t second;
    int32_t came;
    char wide[20];
} keyed_row;

static bool row_before(const void *ctx, const void *a, const void *b)
{
    const keyed_row *x = a, *y = b;
    if (x->key != y->key) return *(const bool *)ctx ? x->key > y->key : x->key < y->key;
    return x->second < y->second;
}

static bool row_key(const void *ctx, const void *a, uint64_t *key)
{
    const bool ordered = purr_sort_key_float(((const keyed_row *)a)->key, key);
    if (*(const bool *)ctx) *key = ~*key;
    return ordered;
}

PURR_TEST(list_sort_by_a_key_is_the_comparison_s)
{
    static const int32_t counts[] = {0, 1, 2, 3, 7, 31, 32, 33, 100, 1000, 6000}; // (The last in chunks)
    static const float odd[] = {0.0f, -0.0f, 1e-45f, -1e-45f, INFINITY, -INFINITY, 3.4e38f, -3.4e38f, 1.0f, -1.0f};
    const uint64_t mark = purr_scratch_mark();
    uint32_t state = 7;
    for (int kind = 0; kind < 6; kind++) { // Spread, few keys, odd ones, all equal, sorted, a NaN among them
        for (size_t c = 0; c < sizeof counts / sizeof counts[0]; c++) {
            for (int down = 0; down < 2; down++) {
                purr_list one = {0}, two = {0};
                for (int32_t i = 0; i < counts[c]; i++) {
                    state = state * 1664525u + 1013904223u;
                    const uint32_t r = state >> 8;
                    keyed_row row = {.second = (int32_t)(r % 3), .came = i};
                    row.key = kind == 0 ? (float)(int32_t)r - 8e6f : kind == 1 ? (float)(r % 5) : kind == 2 ? odd[r % 10] : kind == 3 ? 4.0f : (float)i;
                    if (kind == 5 && i == counts[c] / 2) row.key = NAN;
                    memcpy(purr_list_add(&one, sizeof row, PURR_IN_SCRATCH), &row, sizeof row);
                    memcpy(purr_list_add(&two, sizeof row, PURR_IN_SCRATCH), &row, sizeof row);
                }
                const bool falls = down != 0;
                purr_list_sort(&one, sizeof(keyed_row), row_before, &falls);
                purr_list_sort_keyed(&two, sizeof(keyed_row), row_key, row_before, &falls, true);
                bool same = purr_list_count(one) == counts[c] && purr_list_count(two) == counts[c];
                for (int32_t i = 0; i < counts[c] && same; i++) {
                    const keyed_row *x = purr_list_at(one, i, sizeof(keyed_row)), *y = purr_list_at(two, i, sizeof(keyed_row));
                    same = x->came == y->came;
                }
                PURR_CHECK(same);
                purr_scratch_reset(mark);
            }
        }
    }
    // The ends of the whole numbers and the doubles
    static const int32_t ints[] = {INT32_MIN, -1, 0, 1, INT32_MAX};
    static const int64_t longs[] = {INT64_MIN, -5000000000, -1, 0, 5000000000, INT64_MAX};
    static const double doubles[] = {-INFINITY, -1.5, -1e-300, 0.0, 1e-300, 1.5, INFINITY};
    uint64_t a, b;
    for (int i = 1; i < 5; i++) PURR_CHECK(purr_sort_key_int(ints[i - 1], &a) && purr_sort_key_int(ints[i], &b) && a < b);
    for (int i = 1; i < 6; i++) PURR_CHECK(purr_sort_key_long(longs[i - 1], &a) && purr_sort_key_long(longs[i], &b) && a < b);
    for (int i = 1; i < 7; i++) PURR_CHECK(purr_sort_key_double(doubles[i - 1], &a) && purr_sort_key_double(doubles[i], &b) && a < b);
    PURR_CHECK(purr_sort_key_double(-0.0, &a) && purr_sort_key_double(0.0, &b) && a == b);
    PURR_CHECK(!purr_sort_key_double((double)NAN, &a) && !purr_sort_key_float(NAN, &a));
}

typedef struct text_row {
    purr_str name;
    int32_t second;
    int32_t came;
} text_row;

typedef struct text_order {
    int fold;
    bool down;
    bool ties;
} text_order;

static bool text_before(const void *ctx, const void *a, const void *b)
{
    const text_order *t = ctx;
    const text_row *x = a, *y = b;
    const int32_t order = t->fold == PURR_FOLD_NONE ? purr_str_compare(x->name, y->name) : purr_str_compare_folded(x->name, y->name, t->fold == PURR_FOLD_UPPER);
    if (order != 0) return t->down ? order > 0 : order < 0;
    return t->ties && x->second < y->second;
}

static void text_key(const void *ctx, const void *a, purr_str *key)
{
    (void)ctx;
    *key = ((const text_row *)a)->name;
}

PURR_TEST(list_sort_by_text_is_the_comparison_s)
{
    static const int32_t counts[] = {0, 1, 2, 3, 9, 33, 400};
    static const char letters[] = {'a', 'A', 'b', 'Z', '_', '\0', (char)0xC3, (char)0xFF, '0'};
    const uint64_t mark = purr_scratch_mark();
    static char bytes[400][64];
    uint32_t state = 11;
    for (int kind = 0; kind < 6; kind++) { // Any bytes, short; a long shared start; few texts; one text; each longer; parting one by one
        for (size_t c = 0; c < sizeof counts / sizeof counts[0]; c++) {
            for (int how = 0; how < 12; how++) {
                const text_order t = {how % 3, how / 3 % 2 != 0, how / 6 != 0};
                purr_list one = {0}, two = {0};
                for (int32_t i = 0; i < counts[c]; i++) {
                    state = state * 1664525u + 1013904223u;
                    const uint32_t r = state >> 8;
                    int32_t size = kind == 0 ? (int32_t)(r % 12) : kind == 1 ? 40 + (int32_t)(r % 5) : kind == 2 ? (int32_t)(r % 3) * 7 : kind == 3 ? 20 : kind == 4 ? i % 60 : 60;
                    for (int32_t k = 0; k < size; k++) {
                        bytes[i][k] = kind == 0 ? letters[(r >> (k * 2 % 20)) % sizeof letters] : kind == 1 && k > 35 ? letters[(r >> (k % 8 * 2)) % sizeof letters]
                                    : kind == 5 && k == i % 60 ? 'b' : 'a';
                    }
                    const text_row row = {{bytes[i], size, size}, (int32_t)(r % 3), i};
                    memcpy(purr_list_add(&one, sizeof row, PURR_IN_SCRATCH), &row, sizeof row);
                    memcpy(purr_list_add(&two, sizeof row, PURR_IN_SCRATCH), &row, sizeof row);
                }
                purr_list_sort(&one, sizeof(text_row), text_before, &t);
                purr_list_sort_text(&two, sizeof(text_row), text_key, text_before, &t, t.fold, t.down, t.ties);
                bool same = purr_list_count(two) == counts[c];
                for (int32_t i = 0; i < counts[c] && same; i++) {
                    const text_row *x = purr_list_at(one, i, sizeof(text_row)), *y = purr_list_at(two, i, sizeof(text_row));
                    same = x->came == y->came;
                }
                PURR_CHECK(same);
                purr_scratch_reset(mark);
            }
        }
    }
}

PURR_TEST(list_world_lists_grow_in_their_heap)
{
    start();
    for (int32_t i = 0; i < 100; i++) add(&world.scores, i, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 100);
    PURR_CHECK(at(world.scores, 0) == 0 && at(world.scores, 99) == 99);
    PURR_CHECK(at(world.scores, 100) == -999 && at(world.scores, -1) == -999);
    PURR_CHECK(purr_handle_where(world.scores.at) == PURR_IN_MATCH);

    purr_list_remove_at(&world.scores, 10, sizeof(int32_t));
    PURR_CHECK(purr_list_count(world.scores) == 99 && at(world.scores, 10) == 11);
    purr_list_remove_at(&world.scores, 500, sizeof(int32_t));
    PURR_CHECK(purr_list_count(world.scores) == 99);
    *(int32_t *)purr_list_insert(&world.scores, -5, sizeof(int32_t), PURR_IN_MATCH) = 42;
    PURR_CHECK(at(world.scores, 0) == 42 && at(world.scores, 1) == 0);

    purr_heaps_flush(&world.heap);
    const uint64_t used = purr_heaps_of(&world.heap, 0u)->most;
    purr_list_clear(&world.scores, sizeof(int32_t));
    for (int32_t i = 0; i < 100; i++) add(&world.scores, i, PURR_IN_MATCH);
    PURR_CHECK(purr_heaps_of(&world.heap, 0u)->most == used);

    for (int32_t i = 0; i < 20000; i++) add(&world.scores, i, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 20100 && at(world.scores, 20099) == 19999);
}

PURR_TEST(list_copies_are_their_own)
{
    start();
    const uint64_t mark = purr_scratch_mark();
    add(&world.scores, 1, PURR_IN_MATCH);
    add(&world.scores, 2, PURR_IN_MATCH);
    purr_list copy = purr_list_copy(world.scores, sizeof(int32_t));
    add(&copy, 3, PURR_IN_SCRATCH);
    *(int32_t *)purr_list_at_mut(copy, 0, sizeof(int32_t)) = 9;
    PURR_CHECK(purr_list_count(world.scores) == 2 && at(world.scores, 0) == 1);
    PURR_CHECK(purr_list_count(copy) == 3 && at(copy, 0) == 9 && purr_handle_where(copy.at) == PURR_IN_SCRATCH);

    purr_list_set(&world.other, copy, sizeof(int32_t), PURR_IN_MATCH);
    PURR_CHECK(purr_handle_where(world.other.at) == PURR_IN_MATCH);
    purr_scratch_reset(mark);
    PURR_CHECK(purr_list_count(world.other) == 3 && at(world.other, 2) == 3);

    const int32_t three[3] = {7, 8, 9};
    world.other = purr_list_from(three, 3, sizeof(int32_t));
    purr_list_own(&world.other, sizeof(int32_t), PURR_IN_MATCH);
    purr_scratch_reset(mark);
    PURR_CHECK(purr_handle_where(world.other.at) == PURR_IN_MATCH && at(world.other, 1) == 8);

    purr_list_release(&world.other, PURR_IN_MATCH);
    PURR_CHECK(world.other.at == 0 && purr_heaps_of(&world.heap, 0u)->pending != 0);
    purr_heaps_flush(&world.heap);
}

PURR_TEST(list_snapshots_share_until_changed)
{
    start();
    for (int32_t i = 0; i < 10; i++) add(&world.scores, i, PURR_IN_MATCH);
    list_world snapshot = {0};
    snapshot.scores = world.scores;
    purr_heaps_copy(&snapshot.heap, &world.heap);

    *(int32_t *)purr_list_at_mut(world.scores, 3, sizeof(int32_t)) = 33;
    purr_list_remove_at(&world.scores, 0, sizeof(int32_t));
    PURR_CHECK(at(world.scores, 2) == 33 && purr_list_count(world.scores) == 9);

    purr_text_use(&snapshot.heap, NULL);
    PURR_CHECK(at(snapshot.scores, 3) == 3 && purr_list_count(snapshot.scores) == 10);
    purr_text_use(&world.heap, NULL);
    purr_heaps_free(&snapshot.heap);
}

// The flat copy C gets of a chunked list comes from memory kept between calls; two can be out at once (a mesh's vertices and indices).
PURR_TEST(list_flat_copies_keep_their_own_room)
{
    start();
    const uint32_t size = sizeof(int32_t);
    purr_list small = {0};
    purr_list big = {0};
    purr_list between = {0};
    for (int32_t i = 0; i < 6000; i++) add(&small, 0, PURR_IN_MATCH);
    for (int32_t i = 0; i < 40000; i++) add(&big, 0, PURR_IN_MATCH);
    for (int32_t i = 0; i < 20000; i++) add(&between, 0, PURR_IN_MATCH);
    bool small_copied, big_copied, between_copied;
    int32_t *a = purr_list_flatten(small, size, false, &small_copied);
    int32_t *b = purr_list_flatten(big, size, false, &big_copied);
    PURR_REQUIRE(small_copied && big_copied);
    purr_list_unflatten(big, b, size, false, big_copied);
    purr_list_unflatten(small, a, size, false, small_copied);
    int32_t *c = purr_list_flatten(between, size, true, &between_copied);
    PURR_REQUIRE(between_copied);
    for (int32_t i = 0; i < 20000; i++) c[i] = i;
    purr_list_unflatten(between, c, size, true, between_copied);
    bool right = true;
    for (int32_t i = 0; i < 20000; i++) right &= at(between, i) == i;
    PURR_CHECK(right);
}

static bool chunked(const purr_list l)
{
    return l.at && (purr_block_at(l.at)->b & PURR_LIST_CHUNKED);
}

static bool counts_up(const purr_list l, const int32_t from, const int32_t to, const int32_t first)
{
    for (int32_t i = from; i < to; i++) {
        if (at(l, i) != first + (i - from)) return false;
    }
    return true;
}

static bool zeros(const purr_list l, const int32_t from, const int32_t to)
{
    for (int32_t i = from; i < to; i++) {
        if (at(l, i) != 0) return false;
    }
    return true;
}

static void number(const purr_list l)
{
    for (int32_t i = 0; i < purr_list_count(l); i++) *(int32_t *)purr_list_at_mut(l, i, sizeof(int32_t)) = i;
}

static uint32_t pages_apart(const purr_heaps *a, const purr_heaps *b)
{
    const uint32_t ours = purr_heaps_pages_apart(a, b), theirs = purr_heaps_pages_apart(b, a);
    return ours > theirs ? ours : theirs;
}

PURR_TEST(list_resize_in_a_world)
{
    start();
    const uint32_t size = sizeof(int32_t);
    const int32_t per = (int32_t)(PURR_LIST_CHUNK / size);
    purr_list_resize(&world.scores, 10, size, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 10 && zeros(world.scores, 0, 10) && !chunked(world.scores));
    number(world.scores);
    purr_list_resize(&world.scores, 10, size, PURR_IN_MATCH);
    PURR_CHECK(counts_up(world.scores, 0, 10, 0));
    purr_list_resize(&world.scores, 4, size, PURR_IN_MATCH);
    purr_list_resize(&world.scores, 12, size, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 12 && counts_up(world.scores, 0, 4, 0) && zeros(world.scores, 4, 12));
    purr_list_resize(&world.scores, -3, size, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 0 && at(world.scores, 0) == -999);

    purr_list_resize(&world.scores, 3 * per + 5, size, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 3 * per + 5 && zeros(world.scores, 0, 3 * per + 5) && chunked(world.scores));
    number(world.scores);
    purr_list_resize(&world.scores, 9 * per, size, PURR_IN_MATCH);
    PURR_CHECK(counts_up(world.scores, 0, 3 * per + 5, 0) && zeros(world.scores, 3 * per + 5, 9 * per));
    number(world.scores);
    purr_heaps_flush(&world.heap);
    const uint64_t used = purr_heaps_of(&world.heap, 0u)->most;

    purr_list_resize(&world.scores, 4 * per, size, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 4 * per && counts_up(world.scores, 0, 4 * per, 0));
    PURR_CHECK((purr_block_at(world.scores.at)->b & ~PURR_LIST_CHUNKED) == 4u && purr_heaps_of(&world.heap, 0u)->pending != 0);
    purr_list_resize(&world.scores, per + 7, size, PURR_IN_MATCH);
    PURR_CHECK((purr_block_at(world.scores.at)->b & ~PURR_LIST_CHUNKED) == 2u);
    purr_heaps_flush(&world.heap);
    purr_list_resize(&world.scores, 9 * per, size, PURR_IN_MATCH);
    PURR_CHECK(purr_heaps_of(&world.heap, 0u)->most == used);
    PURR_CHECK(counts_up(world.scores, 0, per + 7, 0) && zeros(world.scores, per + 7, 9 * per));

    number(world.scores);
    purr_list_remove_at(&world.scores, 9 * per - 1, size);
    purr_list_resize(&world.scores, 9 * per, size, PURR_IN_MATCH);
    PURR_CHECK(at(world.scores, 9 * per - 2) == 9 * per - 2 && at(world.scores, 9 * per - 1) == 0);
    purr_list_clear(&world.scores, size);
    purr_list_resize(&world.scores, 9 * per, size, PURR_IN_MATCH);
    PURR_CHECK(zeros(world.scores, 0, 9 * per) && purr_heaps_of(&world.heap, 0u)->most == used);

    number(world.scores);
    purr_list_resize(&world.scores, 3, size, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 3 && counts_up(world.scores, 0, 3, 0) && at(world.scores, 3) == -999);
    purr_list_resize(&world.scores, 0, size, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 0 && world.scores.at == 0);
    purr_heaps_flush(&world.heap);
    purr_list_resize(&world.scores, 6, size, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 6 && zeros(world.scores, 0, 6) && !chunked(world.scores));
    purr_list_resize(&world.scores, per, size, PURR_IN_MATCH);
    PURR_CHECK(!chunked(world.scores) && zeros(world.scores, 0, per));
    purr_list_resize(&world.scores, per + 1, size, PURR_IN_MATCH);
    PURR_CHECK(chunked(world.scores) && zeros(world.scores, 0, per + 1));
}

PURR_TEST(list_resize_shares_with_snapshots)
{
    start();
    const uint32_t size = sizeof(int32_t);
    const int32_t per = (int32_t)(PURR_LIST_CHUNK / size);
    purr_list_resize(&world.scores, 8 * per, size, PURR_IN_MATCH);
    number(world.scores);
    list_world snapshot = {0};
    snapshot.scores = world.scores;
    purr_heaps_copy(&snapshot.heap, &world.heap);

    purr_list_resize(&world.scores, 8 * per, size, PURR_IN_MATCH);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 0);
    purr_list_resize(&world.scores, 8 * per - 10, size, PURR_IN_MATCH);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 2);
    purr_list_resize(&world.scores, 8 * per, size, PURR_IN_MATCH);
    PURR_CHECK(counts_up(world.scores, 0, 8 * per - 10, 0) && zeros(world.scores, 8 * per - 10, 8 * per));
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 2);

    purr_text_use(&snapshot.heap, NULL);
    PURR_CHECK(purr_list_count(snapshot.scores) == 8 * per && counts_up(snapshot.scores, 0, 8 * per, 0));
    purr_text_use(&world.heap, NULL);
    purr_heaps_free(&snapshot.heap);
}

PURR_TEST(list_resize_in_the_scratch_area)
{
    start();
    const uint32_t size = sizeof(int32_t);
    const uint64_t mark = purr_scratch_mark();
    memset(purr_scratch_memory(1u << 16), 0xEE, 1u << 16); // What a list made next finds there
    purr_scratch_reset(mark);

    purr_list local = {0};
    purr_list_resize(&local, 100, size, PURR_IN_SCRATCH);
    PURR_CHECK(purr_list_count(local) == 100 && zeros(local, 0, 100) && purr_handle_where(local.at) == PURR_IN_SCRATCH);
    number(local);
    purr_list_resize(&local, 40, size, PURR_IN_SCRATCH);
    purr_list_resize(&local, 3000, size, PURR_IN_SCRATCH);
    PURR_CHECK(purr_list_count(local) == 3000 && counts_up(local, 0, 40, 0) && zeros(local, 40, 3000));
    purr_list_resize(&local, 0, size, PURR_IN_SCRATCH);
    add(&local, 5, PURR_IN_SCRATCH);
    PURR_CHECK(purr_list_count(local) == 1 && at(local, 0) == 5);

    purr_list_resize(&world.scores, 20000, size, PURR_IN_MATCH);
    number(world.scores);
    purr_list borrowed = world.scores;
    purr_list_resize(&borrowed, 5000, size, PURR_IN_SCRATCH);
    PURR_CHECK(purr_handle_where(borrowed.at) == PURR_IN_SCRATCH && purr_list_count(borrowed) == 5000 && counts_up(borrowed, 0, 5000, 0));
    borrowed = world.scores;
    purr_list_resize(&borrowed, 25000, size, PURR_IN_SCRATCH);
    PURR_CHECK(purr_handle_where(borrowed.at) == PURR_IN_SCRATCH && counts_up(borrowed, 0, 20000, 0) && zeros(borrowed, 20000, 25000));
    PURR_CHECK(purr_list_count(world.scores) == 20000 && counts_up(world.scores, 0, 20000, 0));
    purr_scratch_reset(mark);
}

// What a world's list is after `more` zeros added to the `first` it has (numbered), one by one or in one go
typedef struct grown_list {
    purr_handle at;
    uint64_t used;
    int32_t count;
    bool chunked, right;
} grown_list;

static grown_list grow_list(const int32_t first, const uint32_t more, const bool at_once)
{
    start();
    const uint32_t size = sizeof(int32_t);
    for (int32_t i = 0; i < first; i++) add(&world.scores, i, PURR_IN_MATCH);
    if (at_once) purr_list_add_zeros(&world.scores, more, size, PURR_IN_MATCH);
    else
        for (uint32_t i = 0; i < more; i++) (void)purr_list_add(&world.scores, size, PURR_IN_MATCH);
    purr_heaps_flush(&world.heap);
    const int32_t count = purr_list_count(world.scores);
    return (grown_list){world.scores.at, purr_heaps_of(&world.heap, 0u)->taken, count, chunked(world.scores),
                        counts_up(world.scores, 0, first, 0) && zeros(world.scores, first, count)};
}

PURR_TEST(list_add_zeros_leaves_what_adding_one_by_one_does)
{
    const int32_t per = (int32_t)(PURR_LIST_CHUNK / sizeof(int32_t));
    const int32_t firsts[] = {0, 3, 4, per - 1, per, per + 1, 3 * per + 5};
    const uint32_t mores[] = {0, 1, 5, (uint32_t)per, (uint32_t)per + 1, 4u * (uint32_t)per + 3};
    bool same = true;
    for (size_t f = 0; f < sizeof firsts / sizeof firsts[0]; f++)
        for (size_t m = 0; m < sizeof mores / sizeof mores[0]; m++) {
            const grown_list one = grow_list(firsts[f], mores[m], false);
            const grown_list all = grow_list(firsts[f], mores[m], true);
            same &= one.right && all.right && one.at == all.at && one.used == all.used && one.count == all.count &&
                    one.chunked == all.chunked && all.count == firsts[f] + (int32_t)mores[m];
        }
    PURR_CHECK(same);

    // In the scratch area, whose memory is whatever was there
    start();
    const uint64_t mark = purr_scratch_mark();
    memset(purr_scratch_memory(1u << 16), 0xEE, 1u << 16);
    purr_scratch_reset(mark);
    purr_list local = {0};
    add(&local, 7, PURR_IN_SCRATCH);
    purr_list_add_zeros(&local, 3000, sizeof(int32_t), PURR_IN_SCRATCH);
    PURR_CHECK(purr_list_count(local) == 3001 && at(local, 0) == 7 && zeros(local, 1, 3001));
    PURR_CHECK(purr_handle_where(local.at) == PURR_IN_SCRATCH);
    purr_scratch_reset(mark);
}

// Adding where there's room finds the list once (add_in_place), and through a cache once for as long as nothing moves
// (purr_list_cached_add): both leave the bytes the whole way does, as inserting at the end goes, and the kept world's as
// they were
typedef enum grown_by { BY_INSERTING, BY_ADDING, BY_CACHE } grown_by;

static purr_list_cache ends[2]; // The caches of world.scores and world.other

static void *grow_one(purr_list *l, const uint32_t size, const grown_by how)
{
    return how == BY_INSERTING ? purr_list_insert(l, purr_list_count(*l), size, PURR_IN_MATCH)
         : how == BY_ADDING    ? purr_list_add(l, size, PURR_IN_MATCH)
                               : purr_list_cached_add(&ends[l == &world.other], l, size, PURR_IN_MATCH);
}

// What a system does to a list between two it adds: reads and writes elements in any chunk through the same cache, and
// empties, shortens and lengthens it past the cache
static bool between_adds(const uint32_t i, purr_list *l, const uint32_t size)
{
    purr_list_cache *const c = &ends[l == &world.other];
    const int32_t count = purr_list_count(*l), at = count ? (int32_t)(i * 7919u % (uint32_t)count) : 0;
    bool same = true;
    if (i % 5u == 0u) same &= purr_list_cached_at(c, *l, at, size) == purr_list_at(*l, at, size) && !purr_list_cached_at(c, *l, count, size);
    if (i % 13u == 0u && count) memset(purr_list_cached_at_mut(c, *l, at, size), (int)(i & 0x7fu), size);
    if (i % 17u == 0u) same &= purr_list_cached_count(c, *l, size) == count;
    if (i % 501u == 0u) purr_list_clear(l, size);
    if (i % 211u == 0u) purr_list_resize(l, count / 2, size, PURR_IN_MATCH);
    if (i % 307u == 0u) purr_list_resize(l, count + 9, size, PURR_IN_MATCH);
    return same;
}

static uint64_t grown_hash(const uint32_t size, const grown_by how, bool *kept)
{
    start();
    uint64_t hash = 0;
    for (uint32_t i = 0; i < 4000u; i++) {
        purr_list *const l = i % 7u ? &world.scores : &world.other;
        const uint8_t *const at = grow_one(l, size, how);
        for (uint32_t k = 0; k < size; k++) *kept &= at && at[k] == 0u;
        if (at) memset((void *)(uintptr_t)at, (int)(i & 0xffu) | 1, size);
        if (i % 11u == 0u) purr_list_remove_at(l, purr_list_count(*l) / 2, size);
        *kept &= between_adds(i, l, size);
        if (i % 401u == 0u) { // Its first chunk alone, and as long again: the last one is another now
            const int32_t many = purr_list_count(*l);
            purr_list_resize(l, 1, size, PURR_IN_MATCH);
            purr_list_resize(l, many, size, PURR_IN_MATCH);
            *kept &= grow_one(l, size, how) != NULL;
        }
        if (i % 97u) continue;
        // One more, with a world kept from before it and nothing else written since the last hash. It's another tick, so
        // the function's caches are another's
        memset(ends, 0, sizeof ends);
        purr_heaps was = {0};
        hash = purr_heaps_hash(hash, &world.heap);
        purr_heaps_copy(&was, &world.heap);
        const purr_list then = *l;
        const int32_t count = purr_list_count(then);
        *kept &= grow_one(l, size, how) && grow_one(l, size, how) && purr_list_count(*l) == count + 2 && purr_list_read_count(&was, then) == count;
        memset(ends, 0, sizeof ends);
        hash = purr_heaps_hash(hash, &world.heap);
        purr_heaps_free(&was);
    }
    purr_heaps_flush(&world.heap);
    return purr_heaps_hash(hash, &world.heap);
}

PURR_TEST(list_adding_where_there_is_room_leaves_what_the_whole_way_does)
{
    static const uint32_t sizes[] = {1, 4, 12, 40, 700};
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        bool kept = true;
        const uint64_t whole = grown_hash(sizes[i], BY_INSERTING, &kept);
        PURR_CHECK(whole && grown_hash(sizes[i], BY_ADDING, &kept) == whole);
        PURR_CHECK(grown_hash(sizes[i], BY_CACHE, &kept) == whole);
        PURR_CHECK(kept);
    }
    start();
}

static void make(purr_list *l, const uint32_t where, const uint32_t count, const int32_t first, const uint32_t said)
{
    purr_list_out out;
    purr_list_out_begin(&out, sizeof(int32_t));
    int32_t *room = purr_list_out_room(&out, count);
    for (uint32_t i = 0; i < count; i++) room[i] = first + (int32_t)i;
    purr_list_out_count(&out, said);
    purr_list_out_end(&out, l, where);
}

PURR_TEST(list_out_makes_the_list)
{
    start();
    const int32_t per = (int32_t)(PURR_LIST_CHUNK / sizeof(int32_t));
    make(&world.scores, PURR_IN_MATCH, 10, 100, 10);
    PURR_CHECK(purr_list_count(world.scores) == 10 && counts_up(world.scores, 0, 10, 100) && !chunked(world.scores));
    PURR_CHECK(purr_handle_where(world.scores.at) == PURR_IN_MATCH);
    make(&world.scores, PURR_IN_MATCH, (uint32_t)(5 * per + 3), 7, (uint32_t)(5 * per + 3));
    PURR_CHECK(purr_list_count(world.scores) == 5 * per + 3 && counts_up(world.scores, 0, 5 * per + 3, 7) && chunked(world.scores));
    purr_heaps_flush(&world.heap);
    const uint64_t used = purr_heaps_of(&world.heap, 0u)->most;
    make(&world.scores, PURR_IN_MATCH, (uint32_t)(2 * per), 50, (uint32_t)(2 * per));
    PURR_CHECK(purr_list_count(world.scores) == 2 * per && counts_up(world.scores, 0, 2 * per, 50));
    PURR_CHECK((purr_block_at(world.scores.at)->b & ~PURR_LIST_CHUNKED) == 2u);
    make(&world.scores, PURR_IN_MATCH, 3, 9, 3);
    PURR_CHECK(purr_list_count(world.scores) == 3 && counts_up(world.scores, 0, 3, 9) && at(world.scores, 3) == -999);
    purr_heaps_flush(&world.heap);
    make(&world.scores, PURR_IN_MATCH, (uint32_t)(5 * per + 3), 1, (uint32_t)(5 * per + 3));
    PURR_CHECK(counts_up(world.scores, 0, 5 * per + 3, 1) && purr_heaps_of(&world.heap, 0u)->most == used);

    make(&world.scores, PURR_IN_MATCH, 100, 0, 60);
    PURR_CHECK(purr_list_count(world.scores) == 60 && counts_up(world.scores, 0, 60, 0));
    make(&world.scores, PURR_IN_MATCH, 100, 0, 5000);
    PURR_CHECK(purr_list_count(world.scores) == 100 && counts_up(world.scores, 0, 100, 0));
    make(&world.scores, PURR_IN_MATCH, 100, 0, 0);
    PURR_CHECK(purr_list_count(world.scores) == 0);
    make(&world.scores, PURR_IN_MATCH, 0, 0, 0);
    PURR_CHECK(purr_list_count(world.scores) == 0);

    purr_list_out out;
    purr_list_out_begin(&out, sizeof(int32_t));
    int32_t *room = purr_list_out_room(&out, 8);
    for (int32_t i = 0; i < 8; i++) room[i] = -1;
    purr_list_out_count(&out, 8);
    room = purr_list_out_room(&out, 40000);
    PURR_REQUIRE(room != NULL);
    for (int32_t i = 0; i < 40000; i++) room[i] = i;
    purr_list_out_count(&out, 40000);
    room = purr_list_out_room(&out, 20);
    for (int32_t i = 0; i < 20; i++) room[i] = 300 + i;
    purr_list_out_count(&out, 12);
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 12 && counts_up(world.scores, 0, 12, 300));
    purr_list_out_begin(&out, sizeof(int32_t));
    room = purr_list_out_room(&out, 20);
    purr_list_out_count(&out, 20);
    room = purr_list_out_room(&out, 30);
    for (int32_t i = 0; i < 30; i++) room[i] = i;
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 0);
    purr_list_out_begin(&out, 16);
    PURR_CHECK(purr_list_out_room(&out, 0) == NULL);
    PURR_CHECK(purr_list_out_room(&out, 0x80000000u) == NULL); // Past INT32_MAX, what a list holds
    purr_list_out_end(&out, &world.other, PURR_IN_MATCH);
    PURR_CHECK(world.other.at == 0);

    const uint64_t mark = purr_scratch_mark();
    purr_list local = {0};
    make(&local, PURR_IN_SCRATCH, 50, 5, 50);
    PURR_CHECK(purr_handle_where(local.at) == PURR_IN_SCRATCH && purr_list_count(local) == 50 && counts_up(local, 0, 50, 5));
    make(&local, PURR_IN_SCRATCH, 400000, 2, 400000);
    PURR_CHECK(purr_list_count(local) == 400000 && counts_up(local, 0, 400000, 2));
    make(&local, PURR_IN_SCRATCH, 4, 1, 4);
    PURR_CHECK(purr_list_count(local) == 4 && counts_up(local, 0, 4, 1));
    make(&local, PURR_IN_SCRATCH, 4, 1, 0);
    PURR_CHECK(purr_list_count(local) == 0);
    make(&world.scores, PURR_IN_MATCH, 30000, 0, 30000);
    purr_list named = world.scores;
    make(&named, PURR_IN_SCRATCH, 10, 77, 10);
    PURR_CHECK(purr_handle_where(named.at) == PURR_IN_SCRATCH && counts_up(named, 0, 10, 77));
    PURR_CHECK(purr_list_count(world.scores) == 30000 && counts_up(world.scores, 0, 30000, 0));
    purr_scratch_reset(mark);
}

PURR_TEST(list_out_writes_what_differs)
{
    start();
    const int32_t per = (int32_t)(PURR_LIST_CHUNK / sizeof(int32_t));
    const uint32_t count = (uint32_t)(8 * per);
    make(&world.scores, PURR_IN_MATCH, count, 0, count);
    list_world snapshot = {0};
    snapshot.scores = world.scores;
    purr_heaps_copy(&snapshot.heap, &world.heap);
    const uint64_t before = purr_heaps_hash(0, &world.heap);

    make(&world.scores, PURR_IN_MATCH, count, 0, count);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 0 && purr_heaps_hash(0, &world.heap) == before);

    purr_list_out out;
    purr_list_out_begin(&out, sizeof(int32_t));
    int32_t *room = purr_list_out_room(&out, count);
    for (uint32_t i = 0; i < count; i++) room[i] = (int32_t)i;
    room[5 * per + 9] = -5;
    purr_list_out_count(&out, count);
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 1 && at(world.scores, 5 * per + 9) == -5);
    PURR_CHECK(counts_up(world.scores, 0, 5 * per + 9, 0) && purr_heaps_hash(0, &world.heap) != before);
    PURR_CHECK(counts_up(world.scores, 5 * per + 10, (int32_t)count, 5 * per + 10));

    list_world second = {0};
    second.scores = world.scores;
    purr_heaps_copy(&second.heap, &world.heap);
    const uint32_t fewer = count - (uint32_t)per / 2u;
    purr_list_out_begin(&out, sizeof(int32_t));
    room = purr_list_out_room(&out, fewer);
    for (uint32_t i = 0; i < fewer; i++) room[i] = (int32_t)i + (i >= 7u * (uint32_t)per ? 1 : 0);
    purr_list_out_count(&out, fewer);
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == (int32_t)fewer && counts_up(world.scores, 7 * per, (int32_t)fewer, 7 * per + 1));
    purr_list_resize(&world.scores, (int32_t)count, sizeof(int32_t), PURR_IN_MATCH);
    PURR_CHECK(zeros(world.scores, (int32_t)fewer, (int32_t)count));
    purr_text_use(&second.heap, NULL);
    PURR_CHECK(at(second.scores, 5 * per + 9) == -5 && counts_up(second.scores, 7 * per, (int32_t)count, 7 * per));
    purr_text_use(&world.heap, NULL);
    purr_heaps_free(&second.heap);

    make(&world.scores, PURR_IN_MATCH, 5, 1000, 5);
    purr_heaps_flush(&world.heap);
    purr_text_use(&snapshot.heap, NULL);
    PURR_CHECK(purr_list_count(snapshot.scores) == (int32_t)count && counts_up(snapshot.scores, 0, (int32_t)count, 0));
    PURR_CHECK(purr_heaps_hash(0, &snapshot.heap) == before);
    purr_text_use(&world.heap, NULL);
    purr_heaps_free(&snapshot.heap);
}

static const purr_page *page_of(const purr_heaps *heap, const purr_list l, const int32_t i)
{
    uint32_t place;
    const purr_heap *in = purr_heaps_read(heap, l.at);
    const uint64_t chunk = purr_list_chunk(purr_heap_block(in, purr_handle_offset(l.at)), (uint32_t)i, sizeof(int32_t), &place);
    return in->page[chunk >> PURR_HEAP_PAGE_SHIFT];
}

// What C's parts point at has to be good after C returned: not a function's own variables.
static int32_t given[60000];

static const int32_t *numbers(const uint32_t at, const uint32_t count, const int32_t value)
{
    for (uint32_t i = 0; i < count; i++) given[at + i] = value + (int32_t)i;
    return given + at;
}

static void patch(purr_list *l, const uint32_t where, const uint32_t count, const uint32_t first, const uint32_t said, const int32_t value)
{
    purr_list_out out;
    purr_list_out_begin(&out, sizeof(int32_t));
    purr_list_out_keep(&out, count);
    purr_list_out_part(&out, first, numbers(0, said, value), said);
    purr_list_out_end(&out, l, where);
}

PURR_TEST(list_out_keeps_what_it_holds)
{
    start();
    const int32_t per = (int32_t)(PURR_LIST_CHUNK / sizeof(int32_t));
    const uint32_t count = (uint32_t)(8 * per);
    make(&world.scores, PURR_IN_MATCH, count, 0, count);
    list_world snapshot = {0};
    snapshot.scores = world.scores;
    purr_heaps_copy(&snapshot.heap, &world.heap);
    const uint64_t before = purr_heaps_hash(0, &world.heap);

    purr_list_out out;
    purr_list_out_begin(&out, sizeof(int32_t));
    purr_list_out_keep(&out, count);
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == (int32_t)count && pages_apart(&world.heap, &snapshot.heap) == 0);
    patch(&world.scores, PURR_IN_MATCH, count, (uint32_t)(5 * per + 9), 40, 5 * per + 9);
    patch(&world.scores, PURR_IN_MATCH, count, (uint32_t)(2 * per - 20), (uint32_t)(2 * per), 2 * per - 20);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 0 && purr_heaps_hash(0, &world.heap) == before);

    patch(&world.scores, PURR_IN_MATCH, count, (uint32_t)(5 * per + 9), 3, -50);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 1 && purr_heaps_hash(0, &world.heap) != before);
    PURR_CHECK(counts_up(world.scores, 0, 5 * per + 9, 0) && counts_up(world.scores, 5 * per + 9, 5 * per + 12, -50));
    PURR_CHECK(counts_up(world.scores, 5 * per + 12, (int32_t)count, 5 * per + 12));

    purr_list_out_begin(&out, sizeof(int32_t));
    purr_list_out_keep(&out, count);
    numbers(0, 20, 2 * per - 10);
    given[15] = -7;
    purr_list_out_part(&out, (uint32_t)(2 * per - 10), given, 20);
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 2 && at(world.scores, 2 * per + 5) == -7);
    PURR_CHECK(page_of(&world.heap, world.scores, 2 * per - 5) == page_of(&snapshot.heap, world.scores, 2 * per - 5));
    PURR_CHECK(page_of(&world.heap, world.scores, 2 * per + 5) != page_of(&snapshot.heap, world.scores, 2 * per + 5));

    patch(&world.scores, PURR_IN_MATCH, count, (uint32_t)(6 * per), (uint32_t)per, 1000);
    patch(&world.scores, PURR_IN_MATCH, count, (uint32_t)(3 * per), 12, 2000);
    PURR_CHECK(pages_apart(&world.heap, &snapshot.heap) == 4);
    PURR_CHECK(counts_up(world.scores, 6 * per, 7 * per, 1000) && counts_up(world.scores, 7 * per, 8 * per, 7 * per));
    PURR_CHECK(counts_up(world.scores, 3 * per, 3 * per + 12, 2000) && counts_up(world.scores, 3 * per + 12, 5 * per + 9, 3 * per + 12));
    PURR_CHECK(counts_up(world.scores, 0, 2 * per + 5, 0));

    purr_text_use(&snapshot.heap, NULL);
    PURR_CHECK(purr_list_count(snapshot.scores) == (int32_t)count && counts_up(snapshot.scores, 0, (int32_t)count, 0));
    PURR_CHECK(purr_heaps_hash(0, &snapshot.heap) == before);
    purr_text_use(&world.heap, NULL);
    purr_heaps_free(&snapshot.heap);

    make(&world.scores, PURR_IN_MATCH, count, 0, count);
    patch(&world.scores, PURR_IN_MATCH, count + (uint32_t)per, count + 4u, 6, 77);
    PURR_CHECK(purr_list_count(world.scores) == 9 * per && counts_up(world.scores, 0, (int32_t)count, 0));
    PURR_CHECK(zeros(world.scores, (int32_t)count, (int32_t)count + 4) && counts_up(world.scores, (int32_t)count + 4, (int32_t)count + 10, 77));
    PURR_CHECK(zeros(world.scores, (int32_t)count + 10, 9 * per));
    patch(&world.scores, PURR_IN_MATCH, (uint32_t)(3 * per + 5), (uint32_t)(3 * per), 100, -200);
    PURR_CHECK(purr_list_count(world.scores) == 3 * per + 5 && counts_up(world.scores, 0, 3 * per, 0));
    PURR_CHECK(counts_up(world.scores, 3 * per, 3 * per + 5, -200) && at(world.scores, 3 * per + 5) == -999);
    PURR_CHECK((purr_block_at(world.scores.at)->b & ~PURR_LIST_CHUNKED) == 4u);
    patch(&world.scores, PURR_IN_MATCH, (uint32_t)(3 * per + 5), (uint32_t)(4 * per), 10, 1);
    PURR_CHECK(purr_list_count(world.scores) == 3 * per + 5 && counts_up(world.scores, 3 * per, 3 * per + 5, -200));
    purr_list_resize(&world.scores, 9 * per, sizeof(int32_t), PURR_IN_MATCH);
    PURR_CHECK(zeros(world.scores, 3 * per + 5, 9 * per));

    make(&world.scores, PURR_IN_MATCH, count, 0, count);
    purr_list_out_begin(&out, sizeof(int32_t));
    purr_list_out_keep(&out, count);
    for (uint32_t k = 0; k < 500; k++) purr_list_out_part(&out, 37u * k, numbers(k, 1, -(int32_t)k), 1);
    purr_list_out_part(&out, 37u * 20u, numbers(600, 2, 9000), 2);
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    bool right = true;
    for (int32_t i = 0; i < (int32_t)count; i++) {
        const int32_t expected = i == 37 * 20 ? 9000 : i == 37 * 20 + 1 ? 9001 : i % 37 == 0 && i / 37 < 500 ? -(i / 37) : i;
        right &= at(world.scores, i) == expected;
    }
    PURR_CHECK(right);

    make(&world.scores, PURR_IN_MATCH, 100, 0, 100);
    purr_list_out_begin(&out, sizeof(int32_t));
    purr_list_out_part(&out, 0, numbers(0, 4, 50), 4);
    int32_t *room = purr_list_out_room(&out, 10);
    for (int32_t i = 0; i < 10; i++) room[i] = -i;
    purr_list_out_count(&out, 10);
    purr_list_out_keep(&out, 100);
    purr_list_out_part(&out, 2, numbers(10, 3, 500), 3);
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 100 && counts_up(world.scores, 0, 2, 0) && counts_up(world.scores, 2, 5, 500));
    PURR_CHECK(counts_up(world.scores, 5, 100, 5));
    purr_list_out_begin(&out, sizeof(int32_t));
    purr_list_out_keep(&out, 100);
    purr_list_out_part(&out, 2, numbers(0, 3, 900), 3);
    room = purr_list_out_room(&out, 6);
    for (int32_t i = 0; i < 6; i++) room[i] = 40 + i;
    purr_list_out_count(&out, 6);
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 6 && counts_up(world.scores, 0, 6, 40));

    purr_list_out_begin(&out, sizeof(int32_t));
    purr_list_out_keep(&out, 6);
    purr_list_out_count(&out, 9);
    purr_list_out_part(&out, 7, numbers(0, 2, 70), 2);
    purr_list_out_end(&out, &world.scores, PURR_IN_MATCH);
    PURR_CHECK(purr_list_count(world.scores) == 9 && counts_up(world.scores, 0, 6, 40) && at(world.scores, 6) == 0);
    PURR_CHECK(counts_up(world.scores, 7, 9, 70));
    patch(&world.scores, PURR_IN_MATCH, 0x80000000u, 0, 1, 3); // Past INT32_MAX, what a list holds
    PURR_CHECK(purr_list_count(world.scores) == 9 && at(world.scores, 0) == 3 && at(world.scores, 1) == 41);
    patch(&world.scores, PURR_IN_MATCH, 0, 0, 4, 1);
    PURR_CHECK(purr_list_count(world.scores) == 0);
    patch(&world.other, PURR_IN_MATCH, 5, 1, 2, 8);
    PURR_CHECK(purr_list_count(world.other) == 5 && at(world.other, 0) == 0 && counts_up(world.other, 1, 3, 8) && zeros(world.other, 3, 5));

    const uint64_t mark = purr_scratch_mark();
    memset(purr_scratch_memory(1u << 16), 0xEE, 1u << 16);
    purr_scratch_reset(mark);
    purr_list local = {0};
    make(&local, PURR_IN_SCRATCH, 50, 5, 50);
    patch(&local, PURR_IN_SCRATCH, 3000, 60, 4, -1);
    PURR_CHECK(purr_handle_where(local.at) == PURR_IN_SCRATCH && purr_list_count(local) == 3000 && counts_up(local, 0, 50, 5));
    PURR_CHECK(zeros(local, 50, 60) && counts_up(local, 60, 64, -1) && zeros(local, 64, 3000));
    patch(&local, PURR_IN_SCRATCH, 20, 18, 9, 33);
    PURR_CHECK(purr_list_count(local) == 20 && counts_up(local, 0, 18, 5) && counts_up(local, 18, 20, 33));
    make(&world.scores, PURR_IN_MATCH, 30000, 0, 30000);
    for (int32_t round = 0; round < 3; round++) {
        const uint32_t to = round == 0 ? 30000u : round == 1 ? 31000u : 12000u;
        purr_list named = world.scores;
        patch(&named, PURR_IN_SCRATCH, to, 10, 5, -9);
        PURR_CHECK(purr_handle_where(named.at) == PURR_IN_SCRATCH && purr_list_count(named) == (int32_t)to);
        PURR_CHECK(counts_up(named, 0, 10, 0) && counts_up(named, 10, 15, -9) && counts_up(named, 15, to < 30000u ? (int32_t)to : 30000, 15));
        PURR_CHECK(zeros(named, 30000, (int32_t)to));
        PURR_CHECK(purr_list_count(world.scores) == 30000 && counts_up(world.scores, 0, 30000, 0));
    }
    purr_scratch_reset(mark);
}

// A scratch list read element by element through a cache (as generated code reads a function's own lists) is found
// once: the cache holds it till the list grows into another block or the area goes back to a mark, and is
// writable as soon as it's found, since nothing prepares such a list
PURR_TEST(list_scratch_lists_are_cached_till_they_move)
{
    start();
    const uint64_t mark = purr_scratch_mark();
    purr_list a = {0};
    for (int32_t v = 0; v < 3; v++) add(&a, v * 10, PURR_IN_SCRATCH);
    purr_list_cache c = {0};
    const int32_t *first = purr_list_cached_at(&c, a, 1, sizeof(int32_t));
    PURR_REQUIRE(first != NULL);
    PURR_CHECK(*first == 10 && first == purr_list_at(a, 1, sizeof(int32_t)));
    PURR_CHECK(c.at == a.at && c.heap == NULL && c.writable); // Cached
    PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, a, 2, sizeof(int32_t)) == 20);
    PURR_CHECK(purr_list_cached_at(&c, a, 3, sizeof(int32_t)) == NULL); // Past its count

    int32_t *w = purr_list_cached_at_mut(&c, a, 0, sizeof(int32_t));
    PURR_REQUIRE(w != NULL);
    *w = 5;
    PURR_CHECK(at(a, 0) == 5);

    // Grown past its room: another block, which the cache finds again
    const purr_handle was = a.at;
    for (int32_t v = 3; v < 100; v++) add(&a, v * 10, PURR_IN_SCRATCH);
    PURR_CHECK(a.at != was);
    PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, a, 99, sizeof(int32_t)) == 990 && c.at == a.at);
    PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, a, 0, sizeof(int32_t)) == 5);

    // Back to a mark: what the cache found may be no one's, so it finds the list again
    const uint32_t moves = c.moves;
    purr_scratch_reset(mark);
    purr_list b = {0};
    for (int32_t v = 0; v < 3; v++) add(&b, v + 1, PURR_IN_SCRATCH);
    PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, b, 2, sizeof(int32_t)) == 3);
    PURR_CHECK(c.at == b.at && c.moves != moves);
    purr_scratch_reset(mark);
}

// A world's list in chunks read back and forth between them through one cache, as a search reads a mesh: a read
// in another chunk of the list the cache holds goes to that chunk from the header it found, with nothing else
// looked up again. It reads what purr_list_at reads, among writes through the same cache, after the count went
// down, and after the heap moved.
PURR_TEST(list_caches_read_other_chunks_of_their_list)
{
    start();
    const int32_t per = (int32_t)(PURR_LIST_CHUNK / sizeof(int32_t));
    make(&world.scores, PURR_IN_MATCH, (uint32_t)(4 * per), 0, (uint32_t)(4 * per));
    PURR_REQUIRE(chunked(world.scores));
    purr_list_cache c = {0};
    for (int32_t round = 0; round < 3; round++) {
        for (int32_t n = 0; n < 4; n++) {
            const int32_t i = ((n * 3) % 4) * per + 7 + round; // Chunks 0, 3, 2, 1
            const int32_t *p = purr_list_cached_at(&c, world.scores, i, sizeof(int32_t));
            PURR_CHECK(p != NULL && *p == i && p == purr_list_at(world.scores, i, sizeof(int32_t)));
        }
    }

    // Reads and writes in turn through the one cache: a read after a write reads what was written
    for (int32_t n = 0; n < 4; n++) {
        *(int32_t *)purr_list_cached_at_mut(&c, world.scores, n * per, sizeof(int32_t)) = -n;
        PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, world.scores, ((n + 1) % 4) * per + 1, sizeof(int32_t)) == ((n + 1) % 4) * per + 1);
        PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, world.scores, n * per, sizeof(int32_t)) == -n);
    }

    // One fewer: what's past the new count isn't read, and the rest has moved down a place
    purr_list_remove_at(&world.scores, 0, sizeof(int32_t));
    PURR_CHECK(purr_list_cached_at(&c, world.scores, 4 * per - 1, sizeof(int32_t)) == NULL);
    PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, world.scores, 4 * per - 2, sizeof(int32_t)) == 4 * per - 1);
    PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, world.scores, per - 1, sizeof(int32_t)) == -1);

    // Shorter by chunks, given back: the heap moved, and the cache finds the list again
    const uint32_t moves = c.moves;
    purr_list_resize(&world.scores, 2 * per + 3, sizeof(int32_t), PURR_IN_MATCH);
    PURR_REQUIRE(__atomic_load_n(c.moved, __ATOMIC_RELAXED) != moves);
    PURR_CHECK(purr_list_cached_at(&c, world.scores, 3 * per, sizeof(int32_t)) == NULL);
    PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, world.scores, 2 * per + 2, sizeof(int32_t)) == 2 * per + 3);
    PURR_CHECK(*(const int32_t *)purr_list_cached_at(&c, world.scores, per - 1, sizeof(int32_t)) == -1);
    for (int32_t i = 0; i < 2 * per + 3; i += 97)
        PURR_CHECK(purr_list_cached_at(&c, world.scores, i, sizeof(int32_t)) == purr_list_at(world.scores, i, sizeof(int32_t)));
}

PURR_TEST(list_from_in_copy_to_and_capture)
{
    start();
    const uint32_t per = PURR_LIST_CHUNK / (uint32_t)sizeof(int32_t);
    const uint32_t count = 3u * per + 17u; // Non-aligned tail across 4 chunks
    int32_t *src = malloc(count * sizeof(int32_t));
    int32_t *dst = malloc((count + 8u) * sizeof(int32_t));
    PURR_REQUIRE(src && dst);
    for (uint32_t i = 0; i < count; i++) src[i] = (int32_t)(i * 7u - 13u);

    // Direct heap build produces the same elements and deterministic zeroed trailing slack as purr_list_from + own.
    purr_heaps direct = {0}, ref = {0};
    purr_text_use(&direct, NULL);
    const purr_list a = purr_list_from_in(src, (int32_t)count, sizeof(int32_t), PURR_IN_MATCH);
    PURR_REQUIRE(a.at != 0u && purr_list_count(a) == (int32_t)count && chunked(a));
    memset(dst, 0x5A, (count + 8u) * sizeof(int32_t));
    purr_list_copy_to(a, dst, count + 8u, sizeof(int32_t));
    bool ok = true;
    for (uint32_t i = 0; i < count; i++) ok &= dst[i] == src[i];
    for (uint32_t i = count; i < count + 8u; i++) ok &= dst[i] == 0;
    PURR_CHECK(ok);

    // Rebuilding the exact same list in another fresh heap yields the exact same heap hash (no uninitialized slack).
    purr_text_use(&ref, NULL);
    const purr_list b = purr_list_from_in(src, (int32_t)count, sizeof(int32_t), PURR_IN_MATCH);
    PURR_CHECK(purr_heaps_hash(0, &direct) == purr_heaps_hash(0, &ref));

    // purr_list_capture skips copying when the list already lives in the target heap, and captures from scratch otherwise.
    purr_list already = b;
    const purr_handle handle_before = already.at;
    purr_list_capture(&already, sizeof(int32_t), &ref, PURR_IN_MATCH);
    PURR_CHECK(already.at == handle_before);

    const uint64_t mark = purr_scratch_mark();
    purr_list captured = purr_list_from(src, (int32_t)count, sizeof(int32_t));
    purr_heaps worker_out = {0};
    purr_list_capture(&captured, sizeof(int32_t), &worker_out, PURR_IN_LOCAL);
    purr_scratch_reset(mark);
    PURR_CHECK(purr_list_read_count(&worker_out, captured) == (int32_t)count);
    int32_t *elem = purr_list_at_in(&worker_out, captured, (int32_t)(count - 1u), sizeof(int32_t));
    PURR_CHECK(elem && *elem == src[count - 1u]);
    *elem = 123456;
    purr_text_use(NULL, &worker_out);
    memset(dst, 0, count * sizeof(int32_t));
    purr_list_copy_to(captured, dst, count, sizeof(int32_t));
    PURR_CHECK(dst[0] == src[0] && dst[count - 1u] == 123456);

    purr_text_use(&world.heap, NULL);
    purr_heaps_free(&direct);
    purr_heaps_free(&ref);
    purr_heaps_free(&worker_out);
    free(dst);
    free(src);
}
