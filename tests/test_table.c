#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/table.h"
#include "purr/time.h"
#include "purr_test.h"

// An archetype of entities with a position: the entity column, then a float
// pair, in chunks of 16 rows.
static const uint32_t sizes[] = {sizeof(purr_entity), 2 * sizeof(float)};
static const purr_columns columns = {2, 4, sizes};

// Another, with a third column, for moving rows between them.
static const uint32_t wider_sizes[] = {sizeof(purr_entity), 2 * sizeof(float), sizeof(int32_t)};
static const purr_columns wider = {3, 4, wider_sizes};

static const float *position(const purr_table *t, const uint32_t row)
{
    return purr_table_get(t, &columns, row, 1);
}

static purr_entity entity_at(const purr_table *t, const purr_columns *c, const uint32_t row)
{
    purr_entity e;
    memcpy(&e, purr_table_get(t, c, row, 0), sizeof e);
    return e;
}

// `n` more entities, each with position (row, -row).
static void fill(purr_table *t, purr_entities *entities, const uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        const purr_entity e = purr_entity_create(entities);
        const uint32_t row = purr_table_add(t, &columns);
        *(purr_entity *)purr_table_cell(t, &columns, row, 0) = e;
        float *p = purr_table_cell(t, &columns, row, 1);
        p[0] = (float)row;
        p[1] = -(float)row;
        purr_entity_set_location(entities, e, (purr_location){0, row});
    }
}

PURR_TEST(table_grows_in_chunks)
{
    purr_table t = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 3);
    PURR_CHECK(t.chunks == 1 && t.last_room == 4);
    fill(&t, &entities, 2);
    PURR_CHECK(t.chunks == 1 && t.last_room == 8);
    fill(&t, &entities, 40);
    PURR_CHECK(t.count == 45 && t.chunks == 3 && t.last_room == 16);
    PURR_CHECK(purr_table_rows(&t, columns.shift, 2) == 13);
    PURR_CHECK(position(&t, 0)[0] == 0.0f && position(&t, 4)[0] == 4.0f && position(&t, 44)[1] == -44.0f);
    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(table_remove_leaves_a_hole_the_next_row_fills)
{
    purr_table t = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 17); // A second chunk with one row
    const purr_entity third = entity_at(&t, &columns, 3);
    purr_table_remove(&t, &columns, 3, &entities, 0);
    // A hole: the null entity, the rest of the row as it was, every other row where it was
    PURR_CHECK(t.count == 17 && t.chunks == 2 && t.holes == 1 && purr_table_live(&t) == 16);
    PURR_CHECK(purr_row_gone(purr_table_get(&t, &columns, 3, 0)) && position(&t, 3)[0] == 3.0f);
    PURR_CHECK(!purr_table_whole(&t, 0) && purr_table_whole(&t, 1));
    PURR_CHECK(purr_entity_location(&entities, entity_at(&t, &columns, 16)).row == 16);
    (void)third;
    // Runs of entities skip it
    const purr_entity *e = purr_table_column(&t, &columns, 0, 0);
    uint32_t at = 0;
    PURR_CHECK(purr_table_run(e, &at, 16) == 3 && at == 0);
    at = 3;
    PURR_CHECK(purr_table_run(e, &at, 16) == 16 && at == 4);
    // The next row goes at the end: filling the hole would write its chunk
    fill(&t, &entities, 1);
    PURR_CHECK(t.count == 18 && t.holes == 1 && position(&t, 17)[0] == 17.0f && !purr_table_whole(&t, 0));
    // ...but a hole in the last chunk, which the end is in, is filled, zeroed
    purr_table_remove(&t, &columns, 16, &entities, 0);
    PURR_CHECK(t.count == 18 && t.holes == 2 && !purr_table_whole(&t, 1));
    fill(&t, &entities, 1);
    PURR_CHECK(t.count == 18 && t.holes == 1 && position(&t, 16)[0] == 16.0f && purr_table_whole(&t, 1));
    PURR_CHECK(purr_entity_location(&entities, entity_at(&t, &columns, 16)).row == 16);
    // The last row goes with the holes before it, and its chunk if that's empty
    purr_table_remove(&t, &columns, 16, &entities, 0);
    purr_table_remove(&t, &columns, 15, &entities, 0);
    PURR_CHECK(t.count == 18 && t.holes == 3);
    purr_table_remove(&t, &columns, 17, &entities, 0);
    PURR_CHECK(t.count == 15 && t.chunks == 1 && t.holes == 1 && position(&t, 14)[0] == 14.0f);
    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(table_settle_fills_holes_from_the_end)
{
    purr_table t = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    // A 32nd of the rows or fewer stay where they are
    purr_table_remove(&t, &columns, 0, &entities, 0);
    purr_table_settle(&t, &columns, &entities, 0);
    PURR_CHECK(t.count == 40 && t.holes == 1);
    // Past that they're filled from the end, lowest hole first
    purr_table_remove(&t, &columns, 20, &entities, 0);
    const purr_entity last = entity_at(&t, &columns, 39);
    purr_table_settle(&t, &columns, &entities, 0);
    PURR_CHECK(t.count == 38 && t.holes == 0 && t.hole_from == 38);
    PURR_CHECK(purr_entity_equal(entity_at(&t, &columns, 0), last) && position(&t, 0)[0] == 39.0f);
    PURR_CHECK(purr_entity_location(&entities, last).row == 0);
    for (uint32_t row = 0; row < t.count; row++) {
        const purr_entity e = entity_at(&t, &columns, row);
        PURR_CHECK(!purr_row_gone(&e) && purr_entity_location(&entities, e).row == row);
    }
    // Counted from the rows again, as a world that came as bytes does
    purr_table_remove(&t, &columns, 7, &entities, 0);
    t.holes = 0;
    purr_table_count_holes(&t, &columns);
    PURR_CHECK(t.holes == 1 && t.hole_from == 7 && t.chunk_holes[0] == 1);
    // Settling a table with a snapshot keeps unchanged constant columns shared
    static const uint32_t settle_sizes[] = {sizeof(purr_entity), 4u, 4u};
    static const purr_columns settle_cols = {3, 4, settle_sizes};
    purr_table s = {0}, snap = {0};
    purr_entities se = {0};
    for (uint32_t i = 0; i < 20u; i++) {
        const uint32_t r = purr_table_add(&s, &settle_cols);
        const purr_entity e = purr_entity_create(&se);
        *(purr_entity *)purr_table_cell(&s, &settle_cols, r, 0) = e;
        *(uint32_t *)purr_table_cell(&s, &settle_cols, r, 1) = 777u; // Constant across all rows
        *(uint32_t *)purr_table_cell(&s, &settle_cols, r, 2) = i;
        purr_entity_set_location(&se, e, (purr_location){0, r});
    }
    purr_table_copy(&snap, &s, &settle_cols);
    purr_table_remove(&s, &settle_cols, 1, &se, 0);
    purr_table_remove(&s, &settle_cols, 5, &se, 0);
    purr_table_settle(&s, &settle_cols, &se, 0);
    PURR_CHECK(s.count == 18u && s.holes == 0u);
    PURR_CHECK(s.pages[1] == snap.pages[1]); // Constant 4-byte column stayed shared
    PURR_CHECK(*(const uint32_t *)purr_table_get(&s, &settle_cols, 1, 2) == 19u);
    PURR_CHECK(*(const uint32_t *)purr_table_get(&s, &settle_cols, 5, 2) == 18u);
    PURR_CHECK(purr_entity_location(&se, entity_at(&s, &settle_cols, 1)).row == 1u);
    PURR_CHECK(purr_entity_location(&se, entity_at(&s, &settle_cols, 5)).row == 5u);
    purr_table_free(&snap, &settle_cols);
    purr_table_free(&s, &settle_cols);
    purr_entities_free(&se);
    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(table_move_keeps_shared_columns)
{
    purr_table from = {0};
    purr_table to = {0};
    purr_entities entities = {0};
    fill(&from, &entities, 5);
    const purr_entity moved = entity_at(&from, &columns, 1);
    const purr_entity stays = entity_at(&from, &columns, 2);
    const int32_t map[] = {0, 1, -1};
    const uint32_t row = purr_table_move(&from, &columns, 1, 0, &to, &wider, 1, map, &entities);
    PURR_CHECK(row == 0 && to.count == 1 && from.count == 5 && from.holes == 1);
    PURR_CHECK(((const float *)purr_table_get(&to, &wider, 0, 1))[0] == 1.0f);
    PURR_CHECK(*(const int32_t *)purr_table_get(&to, &wider, 0, 2) == 0);
    const purr_location at = purr_entity_location(&entities, moved);
    PURR_CHECK(at.archetype == 1 && at.row == 0);
    PURR_CHECK(purr_entity_location(&entities, stays).row == 2);
    purr_table_free(&from, &columns);
    purr_table_free(&to, &wider);
    purr_entities_free(&entities);
}

PURR_TEST(table_snapshots_share_until_changed)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_table_copy(&snapshot, &t, &columns);
    const uint64_t before = purr_table_hash(1, &t, &columns);
    PURR_CHECK(purr_table_hash(1, &snapshot, &columns) == before);

    float *p = purr_table_cell(&t, &columns, 20, 1);
    p[0] = 100.0f;
    PURR_CHECK(t.pages[1 * 2 + 1] != snapshot.pages[1 * 2 + 1]);
    PURR_CHECK(t.pages[1 * 2 + 0] == snapshot.pages[1 * 2 + 0]);
    PURR_CHECK(t.pages[0 * 2 + 1] == snapshot.pages[0 * 2 + 1]);
    PURR_CHECK(position(&snapshot, 20)[0] == 20.0f);
    PURR_CHECK(purr_table_hash(1, &t, &columns) != before);

    p = purr_table_cell(&t, &columns, 20, 1);
    p[0] = 20.0f;
    PURR_CHECK(purr_table_hash(1, &t, &columns) == before);

    purr_table_copy(&t, &snapshot, &columns);
    PURR_CHECK(t.pages[1 * 2 + 1] == snapshot.pages[1 * 2 + 1]);
    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(table_lanes_stay_shared_unless_a_row_changed)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_table_copy(&snapshot, &t, &columns);
    const uint64_t before = purr_table_hash(1, &t, &columns);
    const uint8_t *was[1];
    uint8_t *lanes[1];
    PURR_CHECK(purr_table_lanes_shared(&t, &columns, 1, 1, 1));

    purr_table_lanes_begin(&t, &columns, 1, 1, 1, false, was, lanes);
    PURR_CHECK(lanes[0] != purr_page_data(t.pages[1 * 2 + 1]));
    PURR_CHECK(was[0] == lanes[0]);
    for (uint32_t i = 0; i < 16; i++) {
        float *p = (float *)(lanes[0] + i * 8);
        p[0] = (float)(16 + i);
        p[1] = -(float)(16 + i);
    }
    purr_table_lanes_end(&t, &columns, 1, 1, 1, lanes);
    PURR_CHECK(t.pages[1 * 2 + 1] == snapshot.pages[1 * 2 + 1]);
    PURR_CHECK(t.pages[1 * 2 + 1]->hashed != UINT32_MAX);
    PURR_CHECK(purr_table_hash(1, &t, &columns) == before);

    purr_table_lanes_begin(&t, &columns, 1, 1, 1, false, was, lanes);
    ((float *)(lanes[0] + 4 * 8))[0] = 100.0f;
    purr_table_lanes_end(&t, &columns, 1, 1, 1, lanes);
    PURR_CHECK(t.pages[1 * 2 + 1] != snapshot.pages[1 * 2 + 1]);
    PURR_CHECK(position(&t, 20)[0] == 100.0f && position(&t, 21)[0] == 21.0f);
    PURR_CHECK(position(&snapshot, 20)[0] == 20.0f);
    PURR_CHECK(purr_table_hash(1, &t, &columns) != before);
    PURR_CHECK(purr_table_hash(1, &snapshot, &columns) == before);

    PURR_CHECK(!purr_table_lanes_shared(&t, &columns, 1, 1, 1));
    purr_table_lanes_begin(&t, &columns, 1, 1, 1, false, was, lanes);
    PURR_CHECK(lanes[0] == purr_page_data(t.pages[1 * 2 + 1]) && was[0] == lanes[0]);
    purr_table_lanes_end(&t, &columns, 1, 1, 1, lanes);

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(table_lanes_are_written_apart)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_table_copy(&snapshot, &t, &columns);
    const uint64_t before = purr_table_hash(1, &t, &columns);
    const uint8_t *was[1];
    uint8_t *lanes[1];

    purr_table_lanes_begin(&t, &columns, 1, 1, 1, true, was, lanes);
    PURR_CHECK(was[0] == purr_page_data(t.pages[1 * 2 + 1]));
    PURR_CHECK(lanes[0] != was[0]);
    for (uint32_t i = 0; i < 16; i++) memcpy(lanes[0] + i * 8, was[0] + i * 8, 8);
    purr_table_lanes_end(&t, &columns, 1, 1, 1, lanes);
    PURR_CHECK(t.pages[1 * 2 + 1] == snapshot.pages[1 * 2 + 1]);
    PURR_CHECK(t.pages[1 * 2 + 1]->hashed != UINT32_MAX);
    PURR_CHECK(purr_table_hash(1, &t, &columns) == before);

    purr_table_lanes_begin(&t, &columns, 1, 1, 1, true, was, lanes);
    for (uint32_t i = 0; i < 16; i++) memcpy(lanes[0] + i * 8, was[0] + i * 8, 8);
    ((float *)(lanes[0] + 4 * 8))[0] = 100.0f;
    purr_table_lanes_end(&t, &columns, 1, 1, 1, lanes);
    PURR_CHECK(t.pages[1 * 2 + 1] != snapshot.pages[1 * 2 + 1]);
    PURR_CHECK(purr_page_data(t.pages[1 * 2 + 1]) == lanes[0]);
    PURR_CHECK(position(&t, 20)[0] == 100.0f && position(&t, 21)[0] == 21.0f && position(&t, 39)[0] == 39.0f);
    PURR_CHECK(position(&snapshot, 20)[0] == 20.0f);
    PURR_CHECK(purr_table_hash(1, &snapshot, &columns) == before);

    const purr_page *own = t.pages[1 * 2 + 1];
    const uint64_t changed = purr_table_hash(1, &t, &columns);
    purr_table_lanes_begin(&t, &columns, 1, 1, 1, true, was, lanes);
    PURR_CHECK(was[0] == purr_page_data(own) && lanes[0] != was[0]);
    for (uint32_t i = 0; i < 16; i++) memcpy(lanes[0] + i * 8, was[0] + i * 8, 8);
    purr_table_lanes_end(&t, &columns, 1, 1, 1, lanes);
    PURR_CHECK(t.pages[1 * 2 + 1] == own && purr_table_hash(1, &t, &columns) == changed);
    purr_table_lanes_begin(&t, &columns, 1, 1, 1, true, was, lanes);
    for (uint32_t i = 0; i < 16; i++) memcpy(lanes[0] + i * 8, was[0] + i * 8, 8);
    ((float *)(lanes[0] + 5 * 8))[1] = 7.0f;
    purr_table_lanes_end(&t, &columns, 1, 1, 1, lanes);
    PURR_CHECK(position(&t, 21)[1] == 7.0f && position(&t, 20)[0] == 100.0f && position(&t, 22)[0] == 22.0f);
    PURR_CHECK(purr_table_hash(1, &t, &columns) != changed);

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(table_lanes_are_written_in_pieces)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_table_copy(&snapshot, &t, &columns);
    const uint64_t before = purr_table_hash(1, &t, &columns);
    purr_page *shared = t.pages[1 * 2 + 1];
    const uint8_t *was[1];
    uint8_t *lanes[1];

    purr_table_lanes_begin_pieces(&t, &columns, 1, 1, 1, true);
    PURR_CHECK(t.pages[1 * 2 + 1] != shared && shared->refs == 2);
    for (uint32_t piece = 0; piece < 4; piece++) {
        PURR_CHECK(purr_table_lanes_piece(&t, &columns, 1, 1, 1, was, lanes));
        PURR_CHECK(was[0] == purr_page_data(shared) && lanes[0] == purr_page_data(t.pages[1 * 2 + 1]));
        memcpy(lanes[0] + piece * 4 * 8, was[0] + piece * 4 * 8, 4 * 8);
    }
    purr_table_lanes_end_pieces(&t, &columns, 1, 1, 1);
    PURR_CHECK(t.pages[1 * 2 + 1] == shared && shared->refs == 2 && shared->was == 0);
    PURR_CHECK(shared->hashed != UINT32_MAX && purr_table_hash(1, &t, &columns) == before);

    purr_table_lanes_begin_pieces(&t, &columns, 1, 1, 1, true);
    for (uint32_t piece = 0; piece < 4; piece++) {
        purr_table_lanes_piece(&t, &columns, 1, 1, 1, was, lanes);
        memcpy(lanes[0] + piece * 4 * 8, was[0] + piece * 4 * 8, 4 * 8);
        if (piece == 2) ((float *)(lanes[0] + 9 * 8))[0] = 100.0f;
    }
    purr_table_lanes_end_pieces(&t, &columns, 1, 1, 1);
    PURR_CHECK(t.pages[1 * 2 + 1] != shared && shared->refs == 1 && t.pages[1 * 2 + 1]->was == 0);
    PURR_CHECK(position(&t, 25)[0] == 100.0f && position(&t, 24)[0] == 24.0f && position(&t, 31)[0] == 31.0f);
    PURR_CHECK(position(&snapshot, 25)[0] == 25.0f && purr_table_hash(1, &snapshot, &columns) == before);

    purr_page *own = t.pages[1 * 2 + 1];
    purr_table_hash(1, &t, &columns);
    purr_table_lanes_begin_pieces(&t, &columns, 1, 1, 1, false);
    PURR_CHECK(t.pages[1 * 2 + 1] == own && own->hashed == UINT32_MAX);
    PURR_CHECK(!purr_table_lanes_piece(&t, &columns, 1, 1, 1, was, lanes));
    PURR_CHECK(was[0] == purr_page_data(own) && lanes[0] == purr_page_data(own));
    ((float *)(lanes[0] + 3 * 8))[1] = 7.0f;
    purr_table_lanes_end_pieces(&t, &columns, 1, 1, 1);
    PURR_CHECK(t.pages[1 * 2 + 1] == own && position(&t, 19)[1] == 7.0f);

    purr_table_lanes_begin_pieces(&t, &columns, 1, 1, 1, true);
    purr_table_lanes_piece(&t, &columns, 1, 1, 1, was, lanes);
    PURR_CHECK(was[0] == purr_page_data(own) && lanes[0] != was[0]);
    memcpy(lanes[0], was[0], 16 * 8);
    ((float *)(lanes[0]))[0] = -1.0f;
    purr_table_lanes_end_pieces(&t, &columns, 1, 1, 1);
    PURR_CHECK(position(&t, 16)[0] == -1.0f && position(&t, 19)[1] == 7.0f && position(&t, 25)[0] == 100.0f);

    purr_table_lanes_begin_pieces(&t, &columns, 2, 1, 1, true);
    purr_table_lanes_piece(&t, &columns, 2, 1, 1, was, lanes);
    memcpy(lanes[0], was[0], 8 * 8);
    ((float *)(lanes[0]))[1] = 5.0f;
    purr_table_lanes_end_pieces(&t, &columns, 2, 1, 1);
    PURR_CHECK(position(&t, 32)[1] == 5.0f && position(&t, 39)[0] == 39.0f);
    const uint8_t *page = purr_page_data(t.pages[2 * 2 + 1]);
    for (uint32_t i = 8 * 8; i < t.pages[2 * 2 + 1]->size; i++) PURR_REQUIRE(page[i] == 0);

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(table_scatter_writes_what_differs)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_table_copy(&snapshot, &t, &columns);
    const uint64_t before = purr_table_hash(1, &t, &columns);

    float value[2];
    purr_table_gather(&t, &columns, 20, 1, 1, 8, value);
    purr_table_scatter(&t, &columns, 20, 1, 1, 8, value);
    PURR_CHECK(t.pages[1 * 2 + 1] == snapshot.pages[1 * 2 + 1]);
    PURR_CHECK(t.pages[1 * 2 + 1]->hashed != UINT32_MAX && purr_table_hash(1, &t, &columns) == before);

    value[1] = 100.0f;
    purr_table_scatter(&t, &columns, 20, 1, 1, 8, value);
    PURR_CHECK(t.pages[1 * 2 + 1] != snapshot.pages[1 * 2 + 1]);
    PURR_CHECK(position(&t, 20)[0] == 20.0f && position(&t, 20)[1] == 100.0f && position(&t, 21)[1] == -21.0f);
    PURR_CHECK(position(&snapshot, 20)[1] == -20.0f && purr_table_hash(1, &snapshot, &columns) == before);
    PURR_CHECK(purr_table_hash(1, &t, &columns) != before);

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

// A whole component read into scratch and written back with a few fields
// changed. The arena's actor, index and three shot slots occupy 28 lanes.
PURR_TEST(table_round_trips_whole_rows)
{
    enum { LANES = 28, ROWS = 1024 };
    const uint32_t widths[] = {1, 2, 4, 8};
    const bool measure = getenv("PURR_TABLE_METRICS") != NULL;
    for (uint32_t i = 0; i < sizeof widths / sizeof *widths; i++) {
        const uint32_t width = widths[i];
        uint32_t sizes_of[LANES + 1] = {sizeof(purr_entity)};
        for (uint32_t k = 1; k <= LANES; k++) sizes_of[k] = width;
        const purr_columns layout = {LANES + 1, 8, sizes_of};
        purr_table t = {0}, snapshot = {0};
        uint8_t bytes[1 + LANES * 8];
        uint8_t *value = bytes + 1; // No alignment promised by the caller
        for (uint32_t r = 0; r < ROWS; r++) {
            purr_table_add(&t, &layout);
            for (uint32_t b = 0; b < LANES * width; b++) value[b] = (uint8_t)(r + b);
            purr_table_scatter(&t, &layout, r, 1, LANES, width, value);
        }
        purr_table_copy(&snapshot, &t, &layout);
        const uint32_t passes = measure ? 1001u : 1u;
        const uint64_t start = purr_time_now_ns();
        for (uint32_t pass = 0; pass < passes; pass++) {
            for (uint32_t r = 0; r < ROWS; r++) {
                purr_table_gather(&t, &layout, r, 1, LANES, width, value);
                for (uint32_t k = 0; k < LANES; k += 7) value[k * width] ^= 1u;
                purr_table_scatter(&t, &layout, r, 1, LANES, width, value);
            }
        }
        const uint64_t elapsed = purr_time_now_ns() - start;
        if (measure) printf("%u-byte lanes, %u rows, %.2f ns/row\n", width, ROWS, (double)elapsed / (passes * ROWS));
        for (uint32_t r = 0; r < ROWS; r++) {
            purr_table_gather(&t, &layout, r, 1, LANES, width, value);
            for (uint32_t b = 0; b < LANES * width; b++)
                PURR_REQUIRE(value[b] == ((uint8_t)(r + b) ^ (b % (7 * width) == 0)));
        }
        for (uint32_t chunk = 0; chunk < t.chunks; chunk++) {
            for (uint32_t k = 0; k < LANES; k++) {
                const uint32_t at = chunk * layout.count + 1 + k;
                PURR_CHECK((t.pages[at] != snapshot.pages[at]) == (k % 7 == 0));
            }
        }
        purr_table_free(&snapshot, &layout);
        purr_table_free(&t, &layout);
    }
}

PURR_TEST(table_packs_and_unpacks)
{
    purr_table t = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 37);
    const uint32_t size = purr_table_packed_size(&t, &columns);
    uint8_t *bytes = malloc(size);
    purr_writer w = {bytes, size, 0, false, false};
    purr_table_pack(&t, &columns, &w);
    PURR_CHECK(!w.overflow && w.size == size);

    purr_table back = {0};
    purr_reader r = {bytes, size, 0, false};
    PURR_REQUIRE(purr_table_unpack(&back, &columns, &r));
    PURR_CHECK(back.count == 37 && back.chunks == 3);
    PURR_CHECK(purr_table_hash(1, &back, &columns) == purr_table_hash(1, &t, &columns));
    PURR_CHECK(position(&back, 36)[1] == -36.0f);

    purr_table short_of_rows = {0};
    purr_reader cut = {bytes, size - 1u, 0, false};
    PURR_CHECK(!purr_table_unpack(&short_of_rows, &columns, &cut));
    free(bytes);
    purr_table_free(&t, &columns);
    purr_table_free(&back, &columns);
    purr_table_free(&short_of_rows, &columns);
    purr_entities_free(&entities);
}

// A queue's items start with their size, which pushing sets, and are as big
// as they're pushed: a note is 8 bytes, and one with `extra` bytes after it
// that much more.
typedef struct note {
    uint32_t size;
    int32_t value;
} note;

static note *push_note(purr_queue *q, const int32_t value, const uint32_t extra)
{
    note *n = purr_queue_push(q, (uint32_t)sizeof(note) + extra);
    n->value = value;
    return n;
}

static bool notes_from(const purr_queue *q, purr_queue_place at, const int32_t first, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        const note *n = purr_queue_next(q, &at);
        if (!n || n->value != first + i) return false;
    }
    return purr_queue_next(q, &at) == NULL;
}

// Reserve runs, and record the same notes one at a time for comparison. Only
// the requested payload is written, so alignment padding must stay zero too.
static void push_note_runs(purr_queue *runs, purr_queue *ordinary, const int32_t first,
                           const uint32_t count, const uint32_t extra)
{
    for (uint32_t done = 0; done < count;) {
        uint32_t n = count - done;
        uint8_t *items = purr_queue_push_run(runs, (uint32_t)sizeof(note) + extra, &n);
        PURR_REQUIRE(items && n > 0 && n <= count - done);
        uint32_t stride;
        memcpy(&stride, items, sizeof stride);
        for (uint32_t i = 0; i < n; i++) {
            note *a = (note *)(items + i * stride);
            note *b = purr_queue_push(ordinary, (uint32_t)sizeof(note) + extra);
            PURR_REQUIRE(a->size == b->size);
            for (uint32_t byte = (uint32_t)sizeof(a->size); byte < a->size; byte++)
                PURR_CHECK(((const uint8_t *)a)[byte] == 0);
            a->value = b->value = first + (int32_t)(done + i);
            const int pattern = 1 + a->value % 251;
            memset(a + 1, pattern, extra);
            memset(b + 1, pattern, extra);
        }
        done += n;
    }
}

static bool queues_equal(const purr_queue *a, const purr_queue *b)
{
    if (a->count != b->count || purr_queue_hash(7, a) != purr_queue_hash(7, b)) return false;
    purr_queue_place left = {0}, right = {0};
    for (uint32_t i = 0; i < a->count; i++) {
        const note *x = purr_queue_next(a, &left), *y = purr_queue_next(b, &right);
        if (!x || !y || x->size != y->size || memcmp(x, y, x->size)) return false;
    }
    if (purr_queue_next(a, &left) || purr_queue_next(b, &right)) return false;
    const uint32_t size = purr_queue_packed_size(a);
    if (size != purr_queue_packed_size(b)) return false;
    uint8_t *one = malloc(size), *two = malloc(size);
    if (!one || !two) { free(one); free(two); return false; }
    purr_writer w1 = {one, size, 0, false, false}, w2 = {two, size, 0, false, false};
    purr_queue_pack(a, &w1);
    purr_queue_pack(b, &w2);
    const bool equal = !w1.overflow && !w2.overflow && w1.size == size && w2.size == size &&
                       memcmp(one, two, size) == 0;
    free(one);
    free(two);
    return equal;
}

PURR_TEST(table_queue_runs_keep_the_ordinary_format)
{
    purr_queue runs = {0}, ordinary = {0}, snapshot = {0};
    uint32_t zero = 0;
    PURR_CHECK(purr_queue_push_run(&runs, 1, &zero) == NULL && zero == 0);
    PURR_CHECK(runs.count == 0 && runs.pages == 0 && runs.kept == 0 && runs.page == NULL);
    const struct { uint32_t count, extra; } groups[] = {
        {1021, 0}, {17, 1}, {613, 25}, {1, PURR_QUEUE_PAGE - (uint32_t)sizeof(note)},
        {2, 3u * PURR_QUEUE_PAGE + 1u}, {1023, 7}
    };
    int32_t first = 0;
    for (uint32_t i = 0; i < sizeof groups / sizeof groups[0]; i++) {
        push_note_runs(&runs, &ordinary, first, groups[i].count, groups[i].extra);
        first += (int32_t)groups[i].count;
        push_note(&runs, first, 9);
        push_note(&ordinary, first++, 9);
    }
    PURR_CHECK(runs.pages > 5 && notes_from(&runs, (purr_queue_place){0}, 0, first));
    PURR_CHECK(queues_equal(&runs, &ordinary));
    const purr_queue_place end = purr_queue_end(&runs);
    const uint32_t count = runs.count, pages = runs.pages, kept = runs.kept;
    purr_queue_page **const storage = runs.page;
    PURR_CHECK(purr_queue_push_run(&runs, 3u * PURR_QUEUE_PAGE, &zero) == NULL && zero == 0);
    const purr_queue_place after = purr_queue_end(&runs);
    PURR_CHECK(runs.count == count && runs.pages == pages && runs.kept == kept && runs.page == storage);
    PURR_CHECK(end.page == after.page && end.offset == after.offset);

    purr_queue_copy(&snapshot, &runs);
    PURR_CHECK(queues_equal(&snapshot, &ordinary));
    // Dirty payload and padding before reuse: every run item must be zeroed,
    // even where a different size lands over a previous item's size header.
    purr_queue_place at = {0};
    note *item;
    while ((item = purr_queue_next(&runs, &at)) != NULL)
        memset((uint8_t *)item + sizeof item->size, 0xa5, item->size - (uint32_t)sizeof item->size);
    purr_queue_clear(&runs);
    PURR_CHECK(queues_equal(&snapshot, &ordinary));
    purr_queue_clear(&ordinary);
    push_note_runs(&runs, &ordinary, 0, 1500, 13);
    push_note_runs(&runs, &ordinary, 1500, 1, 3u * PURR_QUEUE_PAGE + 1u);
    PURR_CHECK(queues_equal(&runs, &ordinary));
    PURR_CHECK(snapshot.count == count && notes_from(&snapshot, (purr_queue_place){0}, 0, first));
    purr_queue_free(&runs);
    purr_queue_free(&ordinary);
    purr_queue_free(&snapshot);
}

PURR_TEST(table_queue_runs_append_and_resume_reading)
{
    const uint32_t counts[] = {1, 1300};
    for (uint32_t i = 0; i < sizeof counts / sizeof counts[0]; i++) {
        purr_queue to = {0}, from = {0}, ordinary = {0}, part = {0}, snapshot = {0};
        push_note_runs(&to, &ordinary, 0, 11, 9);
        note *const first = to.page[0] ? (note *)(to.page[0] + 1) : NULL;
        purr_queue_place at = purr_queue_end(&to);
        PURR_CHECK(purr_queue_next(&to, &at) == NULL);
        const purr_queue_place end = at;
        push_note_runs(&from, &part, 11, counts[i], 17);
        purr_queue_copy(&snapshot, &from);
        purr_queue_append(&to, &from);
        purr_queue_append(&ordinary, &part);
        PURR_CHECK(from.count == 0 && from.pages == 0 && queues_equal(&to, &ordinary));
        PURR_CHECK(first && first->value == 0);
        PURR_CHECK(notes_from(&to, end, 11, (int32_t)counts[i]));
        const note *next = purr_queue_next(&to, &at);
        PURR_CHECK(next && next->value == 11);
        push_note_runs(&from, &part, 0, 700, 5);
        PURR_CHECK(notes_from(&snapshot, (purr_queue_place){0}, 11, (int32_t)counts[i]));
        PURR_CHECK(queues_equal(&from, &part));
        push_note_runs(&to, &ordinary, 11 + (int32_t)counts[i], 600, 0);
        PURR_CHECK(queues_equal(&to, &ordinary));
        PURR_CHECK(notes_from(&to, (purr_queue_place){0}, 0, 611 + (int32_t)counts[i]));
        purr_queue_free(&to);
        purr_queue_free(&from);
        purr_queue_free(&ordinary);
        purr_queue_free(&part);
        purr_queue_free(&snapshot);
    }
}

PURR_TEST(table_queue_keeps_items_in_place)
{
    purr_queue q = {0};
    const purr_queue_place start = purr_queue_end(&q);
    note *first = push_note(&q, 5, 0);
    PURR_CHECK(first->size == 8);
    for (int32_t i = 1; i < 3000; i++) push_note(&q, 5 + i, (uint32_t)i % 5u * 12u);
    PURR_CHECK(q.count == 3000 && q.pages > 4);
    PURR_CHECK(first->value == 5 && notes_from(&q, start, 5, 3000));
    purr_queue_place at = {0, 0};
    PURR_CHECK(purr_queue_next(&q, &at) == first);
    const note *second = purr_queue_next(&q, &at);
    PURR_CHECK(second->size == 24 && second->value == 6);

    const purr_queue_place end = purr_queue_end(&q);
    at = end;
    PURR_CHECK(purr_queue_next(&q, &at) == NULL && purr_queue_next(&q, &at) == NULL);
    for (int32_t i = 0; i < 700; i++) push_note(&q, 9000 + i, 0);
    PURR_CHECK(notes_from(&q, end, 9000, 700));
    const note *found = purr_queue_next(&q, &at);
    PURR_CHECK(found && found->value == 9000);

    purr_queue copy = {0};
    purr_queue_copy(&copy, &q);
    PURR_CHECK(copy.count == q.count && purr_queue_hash(1, &copy) == purr_queue_hash(1, &q));
    const uint32_t pages = q.pages;
    purr_queue_clear(&q);
    PURR_CHECK(q.count == 0 && q.pages == 0 && q.kept == pages);
    at = (purr_queue_place){0, 0};
    PURR_CHECK(purr_queue_next(&q, &at) == NULL);
    note *again = push_note(&q, 0, 0);
    PURR_CHECK(again == first && again->value == 0 && again->size == 8);
    purr_queue_clear(&q);
    PURR_CHECK(q.kept == 1);
    purr_queue_free(&q);
    purr_queue_free(&copy);
    PURR_CHECK(q.page == NULL && q.kept == 0);
}

PURR_TEST(table_queue_holds_an_item_bigger_than_a_page)
{
    purr_queue q = {0};
    push_note(&q, 1, 0);
    note *big = push_note(&q, 2, 3u * PURR_QUEUE_PAGE);
    memset(big + 1, 0x5a, 3u * PURR_QUEUE_PAGE);
    push_note(&q, 3, 0);
    PURR_CHECK(notes_from(&q, (purr_queue_place){0, 0}, 1, 3));
    PURR_CHECK(((const uint8_t *)(big + 1))[3u * PURR_QUEUE_PAGE - 1u] == 0x5a);
    purr_queue_clear(&q);
    for (int32_t i = 0; i < 2000; i++) push_note(&q, i, 0);
    PURR_CHECK(notes_from(&q, (purr_queue_place){0, 0}, 0, 2000));
    purr_queue_free(&q);
}

PURR_TEST(table_queue_appends_in_order)
{
    for (int32_t had = 0; had < 1400; had += 233) {
        for (int32_t more = 0; more < 2000; more += 371) {
            purr_queue to = {0}, from = {0};
            for (int32_t i = 0; i < had; i++) push_note(&to, i, (uint32_t)i % 3u * 8u);
            for (int32_t i = 0; i < more; i++) push_note(&from, had + i, (uint32_t)i % 4u * 8u);
            purr_queue_append(&to, &from);
            PURR_CHECK(to.count == (uint32_t)(had + more) && from.count == 0 && from.pages == 0);
            PURR_CHECK(notes_from(&to, (purr_queue_place){0, 0}, 0, had + more));
            push_note(&to, had + more, 0);
            PURR_CHECK(notes_from(&to, (purr_queue_place){0, 0}, 0, had + more + 1));
            purr_queue_free(&to);
            purr_queue_free(&from);
        }
    }
}

PURR_TEST(table_queue_hands_pages_over_and_gets_empty_ones_back)
{
    purr_queue world = {0}, task = {0};
    const purr_queue_page *task_page = NULL;
    const purr_queue_page *world_page = NULL;
    for (int tick = 0; tick < 4; tick++) {
        for (int32_t i = 0; i < 1000; i++) push_note(&task, i, 0);
        PURR_CHECK(task.pages == 2);
        if (tick >= 2) PURR_CHECK(task.page[0] == task_page || task.page[0] == world_page);
        const purr_queue_page *filled = task.page[0];
        purr_queue_append(&world, &task);
        PURR_CHECK(world.count == 1000 && world.page[0] == filled);
        PURR_CHECK(task.count == 0 && task.pages == 0);
        PURR_CHECK(notes_from(&world, (purr_queue_place){0, 0}, 0, 1000));
        if (tick == 0) PURR_CHECK(task.kept == 0);
        if (tick >= 1) PURR_CHECK(task.kept == 2 && world.kept == 2);
        if (tick == 1) {
            task_page = task.page[0];
            world_page = world.page[0];
            PURR_CHECK(task_page != world_page);
        }
        purr_queue_clear(&world);
    }
    for (int32_t i = 0; i < 20000; i++) push_note(&task, i, 0);
    purr_queue_append(&world, &task);
    purr_queue_clear(&world);
    PURR_CHECK(world.kept > 30);
    push_note(&task, 1, 0);
    purr_queue_append(&world, &task);
    purr_queue_clear(&world);
    PURR_CHECK(world.kept == 1 && task.kept <= 1);
    purr_queue_free(&world);
    purr_queue_free(&task);
}

static bool note_fits(const void *item)
{
    const note *n = item;
    return n->value >= 0;
}

PURR_TEST(table_queue_packs_whatever_its_pages)
{
    purr_queue straight = {0}, moved = {0}, a = {0}, b = {0};
    for (int32_t i = 0; i < 900; i++) push_note(&straight, i, (uint32_t)i % 7u * 8u);
    for (int32_t i = 0; i < 300; i++) push_note(&a, i, (uint32_t)i % 7u * 8u);
    for (int32_t i = 300; i < 900; i++) push_note(&b, i, (uint32_t)i % 7u * 8u);
    purr_queue_append(&moved, &a);
    purr_queue_append(&moved, &b);
    PURR_CHECK(moved.page[2]->used != straight.page[2]->used);
    PURR_CHECK(purr_queue_hash(7, &moved) == purr_queue_hash(7, &straight));
    const uint32_t size = purr_queue_packed_size(&moved);
    PURR_CHECK(size == purr_queue_packed_size(&straight));
    uint8_t *bytes = malloc(size);
    uint8_t *other = malloc(size);
    purr_writer w = {bytes, size, 0, false, false};
    purr_writer w2 = {other, size, 0, false, false};
    purr_queue_pack(&moved, &w);
    purr_queue_pack(&straight, &w2);
    PURR_CHECK(!w.overflow && w.size == size && memcmp(bytes, other, size) == 0);

    purr_queue back = {0};
    purr_reader r = {bytes, size, 0, false};
    PURR_CHECK(purr_queue_unpack(&back, &r, note_fits) && r.at == size);
    PURR_CHECK(back.count == 900 && purr_queue_hash(7, &back) == purr_queue_hash(7, &straight));
    purr_queue_free(&back);

    purr_reader cut = {bytes, size - 5u, 0, false};
    PURR_CHECK(!purr_queue_unpack(&back, &cut, note_fits));
    purr_queue_free(&back);
    const uint32_t sizes[] = {0u, 4u, 12u, 0xfffffff8u};
    for (int i = 0; i < 4; i++) {
        memcpy(other, bytes, size);
        memcpy(other + 4, &sizes[i], 4);
        purr_reader bad = {other, size, 0, false};
        PURR_CHECK(!purr_queue_unpack(&back, &bad, note_fits));
        purr_queue_free(&back);
    }
    memcpy(other, bytes, size);
    const int32_t refused = -1;
    memcpy(other + 8, &refused, 4);
    purr_reader bad = {other, size, 0, false};
    PURR_CHECK(!purr_queue_unpack(&back, &bad, note_fits));
    purr_queue_free(&back);
    uint32_t many = 0xffffffffu;
    memcpy(other, &many, 4);
    purr_reader few = {other, size, 0, false};
    PURR_CHECK(!purr_queue_unpack(&back, &few, NULL));
    purr_queue_free(&back);

    free(bytes);
    free(other);
    purr_queue_free(&straight);
    purr_queue_free(&moved);
    purr_queue_free(&a);
    purr_queue_free(&b);
}

// Some columns kept as they are (purr_table_keep): the kept table reads what the table held then, whatever
// is written since, with a reference to each page it reads and none to the others.
PURR_TEST(table_keeps_columns_as_they_were)
{
    purr_table t = {0}, kept = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40); // Three chunks
    static const uint32_t named[] = {0u, 1u, 1u}; // (One twice: once)
    purr_table_keep(&kept, &t, &columns, named, 3u);
    PURR_CHECK(kept.count == 40 && kept.chunks == 3 && kept.last_room == t.last_room && kept.holes == 0);
    for (uint32_t c = 0; c < 3; c++) {
        PURR_CHECK(kept.pages[c * 2u] == t.pages[c * 2u] && kept.pages[c * 2u + 1u] == t.pages[c * 2u + 1u]);
        PURR_CHECK(t.pages[c * 2u + 1u]->refs == 2u);
    }
    // Whoever writes a kept page copies it first: the kept table is as it was
    float *p = purr_table_cell(&t, &columns, 20, 1);
    p[0] = 500.0f;
    PURR_CHECK(kept.pages[3] != t.pages[3] && kept.pages[1] == t.pages[1]);
    PURR_CHECK(((const float *)purr_table_get(&kept, &columns, 20, 1))[0] == 20.0f && position(&t, 20)[0] == 500.0f);
    float pair[2];
    purr_table_gather(&kept, &columns, 20, 1, 1, 8, pair);
    PURR_CHECK(pair[0] == 20.0f && pair[1] == -20.0f);
    // A row that comes after is none of the kept table's
    fill(&t, &entities, 1);
    PURR_CHECK(t.count == 41 && kept.count == 40);
    PURR_CHECK(purr_entity_equal(entity_at(&kept, &columns, 39), entity_at(&t, &columns, 39)));

    // Kept again: what it held goes, and the table's pages are its own again but the ones kept now
    static const uint32_t entity_only[] = {0u, 9u}; // (A column the table hasn't is nothing)
    purr_table_keep(&kept, &t, &columns, entity_only, 2u);
    PURR_CHECK(kept.count == 41 && kept.pages[0] == t.pages[0] && kept.pages[1] == NULL && kept.pages[3] == NULL);
    PURR_CHECK(t.pages[1]->refs == 1u && t.pages[3]->refs == 1u && t.pages[0]->refs == 2u);
    purr_table_unkeep(&kept, &columns, false);
    PURR_CHECK(kept.count == 0 && kept.chunks == 0 && kept.room >= 3u && t.pages[0]->refs == 1u);
    purr_table_keep(&kept, &t, &columns, named, 3u);
    purr_table_unkeep(&kept, &columns, true);
    PURR_CHECK(kept.pages == NULL && kept.room == 0 && t.pages[1]->refs == 1u);
    // An empty table keeps nothing
    purr_table none = {0};
    purr_table_keep(&kept, &none, &columns, named, 3u);
    PURR_CHECK(kept.count == 0 && kept.chunks == 0);
    purr_table_unkeep(&kept, &columns, true);
    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(table_add_raw_and_scatter_raw_match_ordinary_add_and_scatter)
{
    static const uint32_t lane_sizes[] = {sizeof(purr_entity), 4u, 4u, 4u};
    static const purr_columns lane_cols = {4u, 4u, lane_sizes}; // 16 rows/chunk
    purr_table raw = {0}, plain = {0}, snap_raw = {0}, snap_plain = {0};
    purr_entities e_raw = {0}, e_plain = {0};
    for (uint32_t i = 0; i < 40u; i++) {
        const purr_entity id = {1u, i + 1u};
        const int32_t vals[3] = {i % 3u == 0u ? 0 : (int32_t)(i * 7u + 1u), -(int32_t)i, (int32_t)(i & 1u ? 0 : 99)};
        const uint32_t rr = purr_table_add_raw(&raw, &lane_cols);
        *(purr_entity *)purr_table_cell(&raw, &lane_cols, rr, 0) = id;
        purr_table_scatter_raw(&raw, &lane_cols, rr, 1, 3, 4, vals);
        const uint32_t rp = purr_table_add(&plain, &lane_cols);
        *(purr_entity *)purr_table_cell(&plain, &lane_cols, rp, 0) = id;
        purr_table_scatter(&plain, &lane_cols, rp, 1, 3, 4, vals);
        PURR_REQUIRE(rr == rp);
        if (i == 19u) { // Share pages with snapshots, then leave and fill holes including zero lanes
            purr_table_copy(&snap_raw, &raw, &lane_cols);
            purr_table_copy(&snap_plain, &plain, &lane_cols);
            purr_table_remove(&raw, &lane_cols, 17u, &e_raw, 0u);
            purr_table_remove(&plain, &lane_cols, 17u, &e_plain, 0u);
            purr_table_remove(&raw, &lane_cols, 18u, &e_raw, 0u);
            purr_table_remove(&plain, &lane_cols, 18u, &e_plain, 0u);
        }
    }
    PURR_CHECK(purr_table_hash(1u, &raw, &lane_cols) == purr_table_hash(1u, &plain, &lane_cols));
    PURR_CHECK(purr_table_hash(1u, &snap_raw, &lane_cols) == purr_table_hash(1u, &snap_plain, &lane_cols));
    for (uint32_t r = 0; r < raw.count; r++) {
        int32_t a[3], b[3];
        purr_table_gather(&raw, &lane_cols, r, 1, 3, 4, a);
        purr_table_gather(&plain, &lane_cols, r, 1, 3, 4, b);
        PURR_CHECK(memcmp(a, b, sizeof a) == 0);
    }
    purr_table_free(&raw, &lane_cols);
    purr_table_free(&plain, &lane_cols);
    purr_table_free(&snap_raw, &lane_cols);
    purr_table_free(&snap_plain, &lane_cols);
    purr_entities_free(&e_raw);
    purr_entities_free(&e_plain);
}

PURR_TEST(table_scatter_raw_and_set_entity_keep_unchanged_shared_pages)
{
    static const uint32_t cols_sizes[] = {sizeof(purr_entity), sizeof(purr_entity), 4u, 4u};
    static const purr_columns cols = {4u, 4u, cols_sizes};
    purr_table t = {0}, snap = {0};
    purr_entities entities = {0};
    const purr_entity scene = {1u, 777u};
    for (uint32_t i = 0; i < 10u; i++) {
        const uint32_t r = purr_table_add_raw(&t, &cols);
        *(purr_entity *)purr_table_cell(&t, &cols, r, 0) = (purr_entity){1u, i + 1u};
        purr_table_set_entity(&t, &cols, r, 1u, scene);
        const int32_t v[2] = {(int32_t)i, -1};
        purr_table_scatter_raw(&t, &cols, r, 2u, 2u, 4u, v);
    }
    const uint64_t h0 = purr_table_hash(1u, &t, &cols);
    purr_table_copy(&snap, &t, &cols);
    purr_page *const scene_page = t.pages[1];
    purr_page *const const_lane = t.pages[3];
    PURR_CHECK(scene_page == snap.pages[1] && const_lane == snap.pages[3]);

    // Remove a middle row and refill the hole with the same scene and constant lane (-1): those shared pages stay shared.
    purr_table_remove(&t, &cols, 3u, &entities, 0u);
    const uint32_t reused = purr_table_add_raw(&t, &cols);
    PURR_REQUIRE(reused == 3u);
    *(purr_entity *)purr_table_cell(&t, &cols, reused, 0) = (purr_entity){2u, 99u};
    purr_table_set_entity(&t, &cols, reused, 1u, scene);
    const int32_t v_new[2] = {1234, -1};
    purr_table_scatter_raw(&t, &cols, reused, 2u, 2u, 4u, v_new);
    PURR_CHECK(t.pages[1] == scene_page && scene_page->hashed != UINT32_MAX);
    PURR_CHECK(t.pages[3] == const_lane && const_lane->hashed != UINT32_MAX);
    PURR_CHECK(t.pages[2] != snap.pages[2]);
    PURR_CHECK(purr_table_hash(1u, &snap, &cols) == h0);

    // Changing scene detaches column 1 cleanly without touching snap.
    const purr_entity other_scene = {1u, 888u};
    purr_table_set_entity(&t, &cols, reused, 1u, other_scene);
    PURR_CHECK(t.pages[1] != scene_page);
    PURR_CHECK(purr_entity_equal(*(const purr_entity *)purr_table_get(&t, &cols, reused, 1u), other_scene));
    PURR_CHECK(purr_entity_equal(*(const purr_entity *)purr_table_get(&snap, &cols, reused, 1u), scene));
    PURR_CHECK(purr_table_hash(1u, &snap, &cols) == h0);

    // Copy back onto snap reuses identical pages cleanly and preserves exact hashes.
    const uint64_t h1 = purr_table_hash(1u, &t, &cols);
    purr_table_copy(&snap, &t, &cols);
    PURR_CHECK(snap.pages[3] == const_lane && purr_table_hash(1u, &snap, &cols) == h1);

    purr_table_free(&t, &cols);
    purr_table_free(&snap, &cols);
    purr_entities_free(&entities);
}

// Rows into their lanes in blocks, against each number put where it goes: every mask of six lanes in a row, at each end
// of a component of 64, and wide ones; any count of rows, at rows that aren't a multiple of four
PURR_TEST(lanes_scatter_rows_writes_the_lanes_asked_and_nothing_else)
{
    enum { LANES = 64, ROWS = 40, MOST = 17 };
    static uint32_t given[MOST][LANES + 1], got[LANES][ROWS], expected[LANES][ROWS];
    for (uint32_t i = 0; i < MOST; i++) for (uint32_t k = 0; k <= LANES; k++) given[i][k] = 0x1000000u + i * 1000u + k;
    static const uint64_t wide[] = {UINT64_MAX, UINT64_C(0x07FFFF7E), UINT64_C(0xF0F0F0F0F0F0F0F0), UINT64_C(0xE7E7E7E7E7E7E7E7),
                                    UINT64_C(0x5555555555555555), UINT64_C(0xFFFFFFFF00000000), 0};
    const uint32_t masks = 64u * 2u + (uint32_t)(sizeof wide / sizeof *wide);
    int wrong = 0;
    for (uint32_t m = 0; m < masks; m++) {
        const uint64_t some = m < 64u ? m : m < 128u ? (uint64_t)(m - 64u) << 58 : wide[m - 128u];
        uint8_t *lanes[LANES];
        for (uint32_t k = 0; k < LANES; k++) lanes[k] = some >> k & 1u ? (uint8_t *)got[k] : NULL; // Those not asked for aren't there
        for (uint32_t n = 0; n <= MOST; n++) {
            const uint32_t row = m % 5u + n;
            memset(got, 0xAB, sizeof got);
            memset(expected, 0xAB, sizeof expected);
            for (uint32_t i = 0; i < n; i++) for (uint32_t k = 0; k < LANES; k++) if (some >> k & 1u) expected[k][row + i] = given[i][k];
            purr_lanes_scatter_rows(lanes, row, given, n, sizeof *given, some);
            wrong += memcmp(got, expected, sizeof got) != 0;
        }
    }
    PURR_CHECK(wrong == 0);
}
