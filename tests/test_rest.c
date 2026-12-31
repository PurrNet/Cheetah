#include <string.h>

#include "purr/rest.h"
#include "purr_test.h"

// What a [Rests] system's tasks go by (purr/rest.h), without the compiler: a table of entities with a place of three
// lanes and a mark of one, in chunks of 16 rows.

static const uint32_t sizes[] = {sizeof(purr_entity), 4, 4, 4, 4};
static const purr_columns columns = {5, 4, sizes};
enum { X = 1, MARK = 4, COLUMNS = 5, SYSTEM = 3 };

static void fill(purr_table *t, purr_entities *entities, const uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t row = purr_table_add(t, &columns);
        *(purr_entity *)purr_table_cell(t, &columns, row, 0) = purr_entity_create(entities);
        for (uint32_t k = X; k < COLUMNS; k++) *(float *)purr_table_cell(t, &columns, row, k) = (float)(row * k);
    }
}

// The number of a chunk's entities and its `lanes` from `first` on
static purr_rest number(const purr_table *t, const uint32_t chunk, const uint32_t first, const uint32_t lanes)
{
    purr_rest r = purr_rest_start(SYSTEM, 0, chunk, purr_table_rows(t, columns.shift, chunk));
    purr_rest_lanes(&r, t, &columns, chunk, 0, 1);
    purr_rest_lanes(&r, t, &columns, chunk, first, lanes);
    return r;
}

PURR_TEST(a_chunk_has_one_number_while_its_pages_are_the_same_writing)
{
    purr_table t = {0}, snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    // Written since it was last hashed: nothing can be said of it, or added to that
    purr_rest none = number(&t, 0, X, 3);
    PURR_CHECK(!none.key && !none.holds);
    purr_rest_more(&none);
    PURR_CHECK(!none.key && !none.holds);

    (void)purr_table_hash(1, &t, &columns);
    const purr_rest first = number(&t, 0, X, 3), second = number(&t, 1, X, 3), marks = number(&t, 0, MARK, 1);
    PURR_CHECK(first.key && first.key == number(&t, 0, X, 3).key);
    PURR_CHECK(first.key != second.key && first.key != marks.key);
    // ...and a system's other number of the same pages is another
    purr_rest more = first;
    purr_rest_more(&more);
    PURR_CHECK(more.key && more.key != first.key);
    // The last chunk has 8 rows. One that leaves the end writes nothing, and the chunk isn't the same
    const purr_rest last = number(&t, 2, X, 3);
    purr_table_copy(&snapshot, &t, &columns);
    purr_table_remove(&t, &columns, 39, &entities, 0);
    PURR_CHECK(number(&t, 2, X, 3).key != last.key);

    // A lane written changes the numbers it's in and no other; written back, it's another writing that holds the same
    float *x = purr_table_cell(&t, &columns, 3, X);
    const float was = *x;
    *x = 100.0f;
    PURR_CHECK(!number(&t, 0, X, 3).key && number(&t, 0, MARK, 1).key == marks.key && number(&t, 1, X, 3).key == second.key);
    (void)purr_table_hash(1, &t, &columns);
    PURR_CHECK(number(&t, 0, X, 3).key && number(&t, 0, X, 3).key != first.key && number(&t, 0, X, 3).holds != first.holds);
    *(float *)purr_table_cell(&t, &columns, 3, X) = was;
    (void)purr_table_hash(1, &t, &columns);
    PURR_CHECK(number(&t, 0, X, 3).key != first.key && number(&t, 0, X, 3).holds == first.holds);
    // A world set back to a snapshot has the snapshot's pages, and their numbers
    PURR_CHECK(number(&snapshot, 0, X, 3).key == first.key);
    purr_table_copy(&t, &snapshot, &columns);
    PURR_CHECK(number(&t, 0, X, 3).key == first.key);
    purr_table_free(&snapshot, &columns);
    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(what_a_run_left_as_it_was_is_kept_by_its_number)
{
    purr_rest_forget();
    PURR_CHECK(!purr_rest_kept(77) && !purr_rest_seen(55));
    purr_rest_keep(77);
    PURR_CHECK(purr_rest_kept(77) && !purr_rest_kept(78));
    PURR_CHECK(purr_rest_seen(55)); // Asked about a second time
    // 0 is no number
    purr_rest_keep(0);
    PURR_CHECK(!purr_rest_kept(0) && !purr_rest_seen(0) && !purr_rest_seen(0));
    // More than there is room for: the last ones are there, and none that wasn't kept
    for (uint64_t i = 1; i <= 100000u; i++) purr_rest_keep(i * UINT64_C(0x9E3779B97F4A7C15));
    PURR_CHECK(purr_rest_kept(100000u * UINT64_C(0x9E3779B97F4A7C15)));
    for (uint64_t i = 1; i <= 100000u; i++) PURR_CHECK(!purr_rest_kept(i * UINT64_C(0x9E3779B97F4A7C15) + 1u));
    // Off, nothing has a number, so nothing is left alone
    purr_table t = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 16);
    (void)purr_table_hash(1, &t, &columns);
    purr_rest_set(false);
    PURR_CHECK(!number(&t, 0, X, 3).key && !purr_rest_kept(77));
    purr_rest_set(true);
    PURR_CHECK(number(&t, 0, X, 3).key != 0);
    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(a_run_on_copies_leaves_unchanged_pages_the_writing_they_were)
{
    purr_table t = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    (void)purr_table_hash(1, &t, &columns);
    const purr_rest was = number(&t, 2, X, 3); // (A chunk of 8 rows: what is past them is no row's)
    const uint8_t *in[3];
    uint8_t *out[3];
    purr_rest_lanes_begin(&t, &columns, 2, X, 3, in, out);
    for (uint32_t k = 0; k < 3; k++) {
        PURR_CHECK(in[k] == out[k] && (const void *)out[k] != purr_table_column(&t, &columns, 2, X + k));
        for (uint32_t i = 0; i < 8; i++) PURR_CHECK(((const float *)(const void *)in[k])[i] == (float)((32 + i) * (X + k)));
    }
    purr_table_lanes_end(&t, &columns, 2, X, 3, out);
    PURR_CHECK(number(&t, 2, X, 3).key == was.key);
    // One lane of three changed: it's another writing, and the others the ones they were
    purr_page *const y = t.pages[2 * COLUMNS + X + 1];
    purr_rest_lanes_begin(&t, &columns, 2, X, 3, in, out);
    ((float *)(void *)out[0])[7] = -1.0f;
    purr_table_lanes_end(&t, &columns, 2, X, 3, out);
    PURR_CHECK(!number(&t, 2, X, 3).key && *(const float *)purr_table_get(&t, &columns, 39, X) == -1.0f);
    PURR_CHECK(t.pages[2 * COLUMNS + X + 1] == y && number(&t, 2, X + 1, 2).key != 0);
    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
}

static purr_entity entity(const uint64_t n)
{
    return (purr_entity){n, n * 7u + 1u};
}

PURR_TEST(what_is_above_a_chunk_is_a_few_entities_or_a_few_chunks)
{
    static purr_rest_found found;
    purr_rest_above to;
    // Few are each asked, wherever they lie. One that is gone is one of them
    memset(&to, 0, sizeof to);
    purr_rest_found_start(&found);
    PURR_CHECK(purr_rest_found_add(&found, entity(1), 0, 0) == 1);
    PURR_CHECK(purr_rest_found_add(&found, entity(2), UINT32_MAX, 0) == 1);
    PURR_CHECK(purr_rest_found_add(&found, entity(1), 0, 0) == 0 && found.count == 2);
    PURR_CHECK(purr_rest_found_slots(&found, &to) && to.entities == 2 && to.chunks == 0);
    PURR_CHECK(purr_entity_equal(to.slots[0].entity, entity(1)) && purr_entity_equal(to.slots[1].entity, entity(2)));
    // One for each row lie in a chunk or two, which are asked, and one alone elsewhere is asked itself
    memset(&to, 0, sizeof to);
    purr_rest_found_start(&found);
    for (uint32_t i = 0; i < 1000; i++) PURR_CHECK(purr_rest_found_add(&found, entity(i + 1), 4, i < 600 ? 2 : 3) == 1);
    PURR_CHECK(purr_rest_found_add(&found, entity(5000), 9, 8) == 1);
    for (uint32_t i = 0; i < 1000; i++) PURR_CHECK(purr_rest_found_add(&found, entity(i + 1), 4, i < 600 ? 2 : 3) == 0);
    PURR_CHECK(purr_rest_found_slots(&found, &to) && to.entities == 1 && to.chunks == 2);
    PURR_CHECK(purr_entity_equal(to.slots[0].entity, entity(5000)));
    PURR_CHECK(to.slots[1].of.archetype == 4 && to.slots[1].of.chunk == 2 && to.slots[2].of.archetype == 4 && to.slots[2].of.chunk == 3);
    // More chunks than there are slots, and more entities than there's room for: nothing is said
    purr_rest_found_start(&found);
    for (uint32_t i = 0; i < 20u * 8u; i++) PURR_CHECK(purr_rest_found_add(&found, entity(i + 1), 4, i % 20u) == 1);
    PURR_CHECK(!purr_rest_found_slots(&found, &to));
    purr_rest_found_start(&found);
    for (uint32_t i = 0; i < PURR_REST_FOUND; i++) PURR_CHECK(purr_rest_found_add(&found, entity(i + 1), 4, 0) == 1);
    PURR_CHECK(purr_rest_found_add(&found, entity(PURR_REST_FOUND + 1u), 4, 0) == -1);
    PURR_CHECK(purr_rest_found_add(&found, entity(1), 4, 0) == 0);
}

PURR_TEST(what_was_above_a_chunk_is_kept_with_its_number)
{
    purr_rest_forget();
    purr_rest_above a, b;
    memset(&a, 0, sizeof a);
    a.parents = 6u;
    a.entities = 1u;
    a.slots[0].entity = entity(3);
    PURR_CHECK(!purr_rest_above_of(40, &b));
    purr_rest_above_keep(40, &a);
    PURR_REQUIRE(purr_rest_above_of(40, &b));
    PURR_CHECK(memcmp(&a, &b, sizeof a) == 0);
    PURR_CHECK(!purr_rest_above_of(41, &b) && !purr_rest_above_of(0, &b));
    // What there's too much of is kept as that, so it isn't gone through again
    b = a;
    b.many = 1u;
    purr_rest_above_keep(42, &b);
    PURR_CHECK(purr_rest_above_of(42, &b) && b.many);
    // Kept again with the same number, it's the later that is found
    a.parents = 11u;
    purr_rest_above_keep(40, &a);
    PURR_CHECK(purr_rest_above_of(40, &b) && b.parents == 11u);
    purr_rest_forget();
    PURR_CHECK(!purr_rest_above_of(40, &b));
    // A chunk's number with what is above it: none where either says nothing, its own where nothing above matters
    PURR_CHECK(!purr_rest_under(0, 5) && !purr_rest_under(5, 0) && !purr_rest_under(0, PURR_REST_NO_ABOVE));
    PURR_CHECK(purr_rest_under(5, PURR_REST_NO_ABOVE) == 5u);
    PURR_CHECK(purr_rest_under(5, 6) != 5u && purr_rest_under(5, 6) != purr_rest_under(5, 7) && purr_rest_under(5, 6) == purr_rest_under(5, 6));
    // What is held up there goes into its number byte by byte
    const uint64_t words[2] = {1, 2}, other[2] = {1, 3};
    PURR_CHECK(purr_rest_mix(1, words, sizeof words) == purr_rest_mix(1, words, sizeof words));
    PURR_CHECK(purr_rest_mix(1, words, sizeof words) != purr_rest_mix(1, other, sizeof other));
    PURR_CHECK(purr_rest_mix(1, words, 9) == purr_rest_mix(1, words, 9) && purr_rest_mix(1, words, 8) != purr_rest_mix(1, words, 9));
}

// ---------------------------------------------------------------------------
// Rows

// The same table in chunks of 1,024 rows
static const purr_columns wide = {5, 10, sizes};
static const purr_rest_span spans[] = {{0, 1, false}, {X, 2, true}, {X + 2, 2, false}};
enum { SPANS = 3 };

static void fill_wide(purr_table *t, purr_entities *entities, const uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t row = purr_table_add(t, &wide);
        *(purr_entity *)purr_table_cell(t, &wide, row, 0) = purr_entity_create(entities);
        for (uint32_t k = X; k < COLUMNS; k++) *(float *)purr_table_cell(t, &wide, row, k) = (float)(row * k);
    }
}

static purr_rest_rows *take(const purr_table *t)
{
    return purr_rest_rows_take(SYSTEM, 0, t, &wide, 0, spans, SPANS);
}

// The rows a run is given, a bit each in `ran`, after writing `writes` where it isn't UINT32_MAX. How many there are, or
// UINT32_MAX where nothing is kept of the chunk
static uint32_t run(purr_table *t, const uint64_t above, const uint32_t writes, bool *ran)
{
    const uint32_t rows = purr_table_rows(t, wide.shift, 0);
    memset(ran, 0, rows);
    purr_rest_rows *r = take(t);
    if (r) r = purr_rest_rows_ask(r, t, &wide, 0, spans, SPANS, above, false);
    if (!r) return UINT32_MAX;
    if (purr_rest_rows_none(r)) return 0;
    uint32_t count = 0;
    for (uint32_t at = 0, stop; at < rows; at = stop) {
        stop = purr_rest_rows_run(r, &at, rows);
        if (at == stop) break;
        for (uint32_t i = at; i < stop; i++) ran[i] = true;
        count += stop - at;
    }
    if (writes != UINT32_MAX) *(float *)purr_table_cell(t, &wide, writes, X) += 1.0f;
    PURR_CHECK(purr_rest_rows_ran(r, t, &wide, 0, spans, SPANS));
    return count;
}

PURR_TEST(rows_that_hold_what_they_held_are_left_alone_in_a_chunk_where_others_move)
{
    enum { ROWS = 300 };
    static bool ran[ROWS + 1];
    purr_table t = {0};
    purr_entities entities = {0};
    purr_rest_forget();
    fill_wide(&t, &entities, ROWS);
    // Its first runs keep nothing, as most chunks come to rest
    for (int i = 0; i < PURR_REST_RUNS; i++) PURR_CHECK(!take(&t));
    PURR_CHECK(run(&t, 9, UINT32_MAX, ran) == ROWS);
    // The same again: none is run, whether its pages were hashed since or not
    PURR_CHECK(run(&t, 9, UINT32_MAX, ran) == 0);
    (void)purr_table_hash(1, &t, &wide);
    PURR_CHECK(run(&t, 9, UINT32_MAX, ran) == 0 && run(&t, 9, UINT32_MAX, ran) == 0);
    // Written in one lane or another: those rows, and next time none
    *(float *)purr_table_cell(&t, &wide, 0, X) = -5.0f;
    *(float *)purr_table_cell(&t, &wide, 63, MARK) = -5.0f;
    *(float *)purr_table_cell(&t, &wide, 64, X + 1) = -5.0f;
    *(float *)purr_table_cell(&t, &wide, ROWS - 1, X) = -5.0f;
    PURR_CHECK(run(&t, 9, UINT32_MAX, ran) == 4 && ran[0] && ran[63] && ran[64] && ran[ROWS - 1]);
    PURR_CHECK(run(&t, 9, UINT32_MAX, ran) == 0);
    // Written with what it held: none
    *(float *)purr_table_cell(&t, &wide, 7, X) = (float)(7 * X);
    PURR_CHECK(run(&t, 9, UINT32_MAX, ran) == 0);
    // One that its run changed is run again, until it comes to nothing
    *(float *)purr_table_cell(&t, &wide, 20, X + 2) = -5.0f;
    PURR_CHECK(run(&t, 9, 20, ran) == 1 && ran[20]);
    PURR_CHECK(run(&t, 9, 20, ran) == 1 && ran[20]);
    PURR_CHECK(run(&t, 9, UINT32_MAX, ran) == 1 && ran[20]);
    PURR_CHECK(run(&t, 9, UINT32_MAX, ran) == 0);
    // Something else above them: all. Where nothing can be said of that, nothing is kept or let go of
    PURR_CHECK(run(&t, 0, UINT32_MAX, ran) == UINT32_MAX);
    PURR_CHECK(run(&t, 9, UINT32_MAX, ran) == 0);
    PURR_CHECK(run(&t, 10, UINT32_MAX, ran) == ROWS && run(&t, 10, UINT32_MAX, ran) == 0);
    // One more row, one less, and one that leaves a hole, which isn't run
    fill_wide(&t, &entities, 1);
    PURR_CHECK(run(&t, 10, UINT32_MAX, ran) == 1 && ran[ROWS]);
    purr_table_remove(&t, &wide, ROWS, &entities, 0);
    PURR_CHECK(run(&t, 10, UINT32_MAX, ran) == 0);
    fill_wide(&t, &entities, 1); // Another entity in its place, though it holds the same
    PURR_CHECK(run(&t, 10, UINT32_MAX, ran) == 1 && ran[ROWS]);
    purr_table_remove(&t, &wide, 100, &entities, 0);
    PURR_CHECK(run(&t, 10, UINT32_MAX, ran) == 0);
    PURR_CHECK(run(&t, 11, UINT32_MAX, ran) == ROWS && !ran[100]);
    // Off, nothing is kept
    purr_rest_set(false);
    for (int i = 0; i <= PURR_REST_RUNS; i++) PURR_CHECK(!take(&t));
    purr_rest_set(true);
    purr_rest_forget();
    purr_table_free(&t, &wide);
    purr_entities_free(&entities);
}

PURR_TEST(a_chunk_whose_rows_all_move_is_tried_again_now_and_then)
{
    enum { ROWS = 128 };
    static bool ran[ROWS];
    purr_table t = {0};
    purr_entities entities = {0};
    purr_rest_forget();
    fill_wide(&t, &entities, ROWS);
    uint32_t asked = 0;
    for (uint32_t tick = 0; tick < 1000; tick++) {
        for (uint32_t i = 0; i < ROWS; i++) *(float *)purr_table_cell(&t, &wide, i, X) = (float)(tick * 1000u + i);
        const uint32_t rows = run(&t, 9, UINT32_MAX, ran);
        PURR_CHECK(rows == UINT32_MAX || rows == ROWS);
        asked += rows != UINT32_MAX;
    }
    PURR_CHECK(asked > 10 && asked < 50);
    // It comes to rest: found once it's tried again, and each time from then on
    uint32_t left = 0;
    for (uint32_t tick = 0; tick < 200; tick++) left += run(&t, 9, UINT32_MAX, ran) == 0;
    PURR_CHECK(left > 100 && run(&t, 9, UINT32_MAX, ran) == 0);
    purr_rest_forget();
    purr_table_free(&t, &wide);
    purr_entities_free(&entities);
}

PURR_TEST(rows_are_kept_of_as_many_chunks_as_there_is_room_for)
{
    // Far more systems than places: each finds what was kept of its own rows, or nothing
    purr_table t = {0};
    purr_entities entities = {0};
    purr_rest_forget();
    fill_wide(&t, &entities, 64);
    uint32_t kept = 0;
    for (uint32_t round = 0; round < 40; round++) {
        for (uint32_t system = 0; system < 1000; system++) {
            purr_rest_rows *r = purr_rest_rows_take(system, 0, &t, &wide, 0, spans, SPANS);
            if (r) r = purr_rest_rows_ask(r, &t, &wide, 0, spans, SPANS, 100u + system, false);
            if (!r) continue;
            if (purr_rest_rows_none(r)) kept++;
            else PURR_CHECK(purr_rest_rows_ran(r, &t, &wide, 0, spans, SPANS));
        }
    }
    PURR_CHECK(kept > 0);
    // A build that checks runs them all, and says so where one that would have been left alone changed
    purr_rest_forget();
    for (int i = 0; i < PURR_REST_RUNS; i++) PURR_CHECK(!take(&t));
    for (int i = 0; i < 3; i++) {
        purr_rest_rows *r = take(&t);
        PURR_REQUIRE(r != NULL);
        r = purr_rest_rows_ask(r, &t, &wide, 0, spans, SPANS, 9, true);
        PURR_REQUIRE(r != NULL && !purr_rest_rows_none(r));
        uint32_t at = 0;
        PURR_CHECK(purr_rest_rows_run(r, &at, 64) == 64 && at == 0);
        if (i == 2) *(float *)purr_table_cell(&t, &wide, 3, X) += 1.0f;
        PURR_CHECK(purr_rest_rows_ran(r, &t, &wide, 0, spans, SPANS) == (i < 2));
    }
    purr_rest_forget();
    purr_table_free(&t, &wide);
    purr_entities_free(&entities);
}
