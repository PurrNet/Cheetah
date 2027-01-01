#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "purr/list.h"
#include "purr/rows.h"
#include "purr/text.h"
#include "purr_test.h"

// What a system written in C is handed (purr/rows.h), without the compiler: an
// archetype of entities with a place, a tag of plain values and a narrow
// component, in chunks of 16 rows, as generated code would describe it.

typedef struct place {
    float x;
    float y;
    int32_t hits;
} place;

typedef struct label {
    int64_t id;
    float weight;
    uint8_t lit;
    uint8_t pad[3];
} label;

typedef struct narrow {
    uint16_t a;
    uint16_t b;
    uint16_t c;
} narrow;

// The entity, then each component's lanes: place's three of 4 bytes, label's
// four of 4, and narrow's three of 2, as its size isn't a multiple of 4.
static const uint32_t sizes[] = {sizeof(purr_entity), 4, 4, 4, 4, 4, 4, 4, 2, 2, 2};
static const purr_columns columns = {11, 4, sizes};
enum { PLACE = 1, LABEL = 4, NARROW = 8, COLUMNS = 11 };

// A system that takes `mut place, label, mut narrow`, and one that reads all three.
static const purr_rows_component writes[] = {{PLACE, sizeof(place), 0}, {LABEL, sizeof(label), -1}, {NARROW, sizeof(narrow), 3}};
static const purr_rows_component reads[] = {{PLACE, sizeof(place), -1}, {LABEL, sizeof(label), -1}, {NARROW, sizeof(narrow), -1}};
enum { HELD = 6 }; // place's three lanes and narrow's three

static purr_page **page(purr_table *t, const uint32_t chunk, const uint32_t column)
{
    return &t->pages[chunk * COLUMNS + column];
}

// `n` entities: row r is at (r, -r) with r hits, its label r + 1000, and narrow (r, 2r, 3r).
static void fill(purr_table *t, purr_entities *entities, const uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        const purr_entity e = purr_entity_create(entities);
        const uint32_t row = purr_table_add(t, &columns);
        *(purr_entity *)purr_table_cell(t, &columns, row, 0) = e;
        const place p = {(float)row, -(float)row, (int32_t)row};
        const label l = {(int64_t)row + 1000, 0.5f * (float)row, row % 2 == 0, {0}};
        const narrow w = {(uint16_t)row, (uint16_t)(2 * row), (uint16_t)(3 * row)};
        purr_table_scatter(t, &columns, row, PLACE, 3, 4, &p);
        purr_table_scatter(t, &columns, row, LABEL, 4, 4, &l);
        purr_table_scatter(t, &columns, row, NARROW, 3, 2, &w);
        purr_entity_set_location(entities, e, (purr_location){0, row});
    }
}

static place place_at(const purr_table *t, const uint32_t row)
{
    place p;
    purr_table_gather(t, &columns, row, PLACE, 3, 4, &p);
    return p;
}

static uint32_t apart(purr_table *t, purr_table *snapshot, const uint32_t chunk)
{
    uint32_t count = 0;
    for (uint32_t k = 0; k < COLUMNS; k++) count += *page(t, chunk, k) != *page(snapshot, chunk, k);
    return count;
}

PURR_TEST(rows_are_read_where_they_are)
{
    purr_table t = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_rows rows;
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, reads, 3, NULL, "Read");
    PURR_CHECK(purr_rows_count(&rows) == 16);
    const float *x = purr_rows_floats(&rows, 0, offsetof(place, x));
    const float *y = purr_rows_floats(&rows, 0, offsetof(place, y));
    const int32_t *hits = purr_rows_ints(&rows, 0, offsetof(place, hits));
    PURR_CHECK((const void *)x == purr_table_column(&t, &columns, 1, PLACE));
    PURR_CHECK((const void *)y == purr_table_column(&t, &columns, 1, PLACE + 1));
    PURR_CHECK((const void *)hits == purr_table_column(&t, &columns, 1, PLACE + 2));
    PURR_CHECK(x[0] == 16.0f && y[0] == -16.0f && hits[0] == 16 && x[15] == 31.0f && hits[15] == 31);
    const int32_t *low = purr_rows_ints(&rows, 1, offsetof(label, id));
    const int32_t *high = purr_rows_ints(&rows, 1, offsetof(label, id) + 4);
    PURR_CHECK(low[3] == 1019 && high[3] == 0);
    PURR_CHECK(purr_rows_floats(&rows, 1, offsetof(label, weight))[4] == 10.0f);
    const purr_entity *who = purr_rows_entities(&rows);
    PURR_CHECK(who == purr_table_column(&t, &columns, 1, 0) && who[2].birth == 0 && who[2].lineage == 19);
    label l;
    purr_rows_get(&rows, 1, 5, &l);
    PURR_CHECK(l.id == 1021 && l.weight == 10.5f && !l.lit);
    narrow w;
    purr_rows_get(&rows, 2, 5, &w);
    PURR_CHECK(w.a == 21 && w.b == 42 && w.c == 63);
    purr_rows_end(&rows);

    purr_rows_begin(&rows, &t, &columns, 2, 3, 4, false, reads, 3, NULL, "Read");
    PURR_CHECK(purr_rows_count(&rows) == 4);
    PURR_CHECK(purr_rows_floats(&rows, 0, offsetof(place, x))[0] == 35.0f && purr_entity_equal(purr_rows_entities(&rows)[3], (purr_entity){0, 39}));
    place p;
    purr_rows_get(&rows, 0, 3, &p);
    PURR_CHECK(p.x == 38.0f && p.hits == 38);
    purr_rows_end(&rows);
    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(rows_written_as_they_were_stay_shared)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_table_copy(&snapshot, &t, &columns);
    const uint64_t before = purr_table_hash(1, &t, &columns);
    purr_page *held[HELD];
    purr_rows rows;

    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    PURR_CHECK(purr_rows_floats(&rows, 0, offsetof(place, x))[1] == 17.0f);
    purr_rows_end(&rows);
    PURR_CHECK(apart(&t, &snapshot, 1) == 0);

    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    float *x = purr_rows_floats_mut(&rows, 0, offsetof(place, x));
    PURR_CHECK(*page(&t, 1, PLACE) != *page(&snapshot, 1, PLACE));
    PURR_CHECK(apart(&t, &snapshot, 1) == 1);
    PURR_CHECK(x[0] == 16.0f && x[15] == 31.0f);
    for (uint32_t i = 0; i < 16; i++) x[i] = (float)(16 + i);
    place p;
    purr_rows_get(&rows, 0, 2, &p);
    purr_rows_set(&rows, 0, 2, &p);
    PURR_CHECK(apart(&t, &snapshot, 1) == 1);
    purr_rows_end(&rows);
    PURR_CHECK(apart(&t, &snapshot, 1) == 0);
    PURR_CHECK((*page(&t, 1, PLACE))->hashed != UINT32_MAX);
    PURR_CHECK(purr_table_hash(1, &t, &columns) == before);

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(rows_written_make_their_lanes_their_own)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_table_copy(&snapshot, &t, &columns);
    const uint64_t before = purr_table_hash(1, &t, &columns);
    purr_page *held[HELD];
    purr_rows rows;

    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    int32_t *hits = purr_rows_ints_mut(&rows, 0, offsetof(place, hits));
    hits[4] += 100;
    PURR_CHECK(purr_rows_ints(&rows, 0, offsetof(place, hits))[4] == 120);
    place p;
    purr_rows_get(&rows, 0, 4, &p);
    PURR_CHECK(p.hits == 120 && p.x == 20.0f);
    purr_rows_end(&rows);
    PURR_CHECK(apart(&t, &snapshot, 1) == 1 && *page(&t, 1, PLACE + 2) != *page(&snapshot, 1, PLACE + 2));
    PURR_CHECK(apart(&t, &snapshot, 0) == 0 && apart(&t, &snapshot, 2) == 0);
    PURR_CHECK(place_at(&t, 20).hits == 120 && place_at(&t, 21).hits == 21 && place_at(&snapshot, 20).hits == 20);
    PURR_CHECK(purr_table_hash(1, &t, &columns) != before && purr_table_hash(1, &snapshot, &columns) == before);

    purr_rows_begin(&rows, &t, &columns, 0, 0, 16, true, writes, 3, held, "Write");
    purr_rows_get(&rows, 0, 7, &p);
    p.y = 99.0f;
    purr_rows_set(&rows, 0, 7, &p);
    narrow w;
    purr_rows_get(&rows, 2, 7, &w);
    w.c = 5;
    purr_rows_set(&rows, 2, 7, &w);
    purr_rows_end(&rows);
    PURR_CHECK(apart(&t, &snapshot, 0) == 2);
    PURR_CHECK(*page(&t, 0, PLACE + 1) != *page(&snapshot, 0, PLACE + 1) && *page(&t, 0, NARROW + 2) != *page(&snapshot, 0, NARROW + 2));
    PURR_CHECK(place_at(&t, 7).y == 99.0f && place_at(&t, 7).x == 7.0f && place_at(&t, 8).y == -8.0f);
    purr_table_gather(&t, &columns, 7, NARROW, 3, 2, &w);
    PURR_CHECK(w.a == 7 && w.b == 14 && w.c == 5);

    const uint64_t changed = purr_table_hash(1, &t, &columns);
    const purr_page *own = *page(&t, 1, PLACE + 2);
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    hits = purr_rows_ints_mut(&rows, 0, offsetof(place, hits));
    PURR_CHECK((const void *)hits == purr_page_data(own));
    hits[0] = -1;
    purr_rows_end(&rows);
    PURR_CHECK(*page(&t, 1, PLACE + 2) == own && place_at(&t, 16).hits == -1);
    PURR_CHECK(purr_table_hash(1, &t, &columns) != changed);

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(rows_leave_zeros_past_the_rows)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_table_copy(&snapshot, &t, &columns);
    purr_page *dirty = purr_page_take((*page(&t, 2, PLACE))->size);
    dirty->size = (*page(&t, 2, PLACE))->size;
    memset(purr_page_data(dirty), 0xff, dirty->size);
    purr_page_give(dirty);

    purr_page *held[HELD];
    purr_rows rows;
    purr_rows_begin(&rows, &t, &columns, 2, 0, 8, true, writes, 3, held, "Write");
    purr_rows_floats_mut(&rows, 0, offsetof(place, x))[7] = 1.5f;
    purr_rows_end(&rows);
    const float *x = purr_table_column(&t, &columns, 2, PLACE);
    PURR_CHECK(x[6] == 38.0f && x[7] == 1.5f);
    bool zeros = true;
    for (uint32_t i = 8; i < 16; i++) zeros &= x[i] == 0.0f;
    PURR_CHECK(zeros);
    const uint32_t row = purr_table_add(&t, &columns);
    PURR_CHECK(row == 40 && place_at(&t, 40).x == 0.0f);

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

// The room a run has for the pages its lanes take is whatever generated code's stack held, until one takes a
// page: a run that takes none neither reads it nor writes it (a system that's `mut` to write now and then pays
// nothing for its lanes in the runs it only reads), and one that takes a page has the others' places empty.
PURR_TEST(rows_hold_no_page_until_a_lane_takes_one)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_table_copy(&snapshot, &t, &columns);
    purr_page *const junk = (purr_page *)(uintptr_t)8; // No page: read as one, it stops the test
    purr_page *held[HELD];
    purr_rows rows;

    // Read alone: nothing is taken, and the room is as it was
    for (int i = 0; i < HELD; i++) held[i] = junk;
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    PURR_CHECK(purr_rows_floats(&rows, 0, offsetof(place, x))[1] == 17.0f);
    purr_rows_end(&rows);
    for (int i = 0; i < HELD; i++) PURR_CHECK(held[i] == junk);
    PURR_CHECK(apart(&t, &snapshot, 1) == 0);

    // One lane written, in a page the snapshot shares: that page is the one held, and it's put back where no row
    // changed
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    float *y = purr_rows_floats_mut(&rows, 0, offsetof(place, y));
    for (int i = 0; i < HELD; i++) PURR_CHECK(held[i] == (i == 1 ? *page(&snapshot, 1, PLACE + 1) : NULL));
    y[0] = -16.0f; // What it held
    purr_rows_end(&rows);
    PURR_CHECK(apart(&t, &snapshot, 1) == 0);

    // Touched before anything was taken: the table's own from there, and nothing held to put back
    for (int i = 0; i < HELD; i++) held[i] = junk;
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    purr_rows_touch(&rows, 0, offsetof(place, y));
    purr_rows_end(&rows);
    for (int i = 0; i < HELD; i++) PURR_CHECK(held[i] == junk);
    PURR_CHECK(apart(&t, &snapshot, 1) == 1 && *page(&t, 1, PLACE + 1) != *page(&snapshot, 1, PLACE + 1));

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(rows_in_pieces_write_in_place)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 32);
    purr_table_copy(&snapshot, &t, &columns);
    for (uint32_t k = 0; k < 3; k++) purr_table_column_mut(&t, &columns, 1, PLACE + k);
    const purr_page *own = *page(&t, 1, PLACE);
    purr_page *held[2][HELD];
    purr_rows piece[2];
    purr_rows_begin(&piece[0], &t, &columns, 1, 0, 8, false, writes, 3, held[0], "Write");
    purr_rows_begin(&piece[1], &t, &columns, 1, 8, 8, false, writes, 3, held[1], "Write");
    for (uint32_t i = 0; i < 2; i++) {
        float *x = purr_rows_floats_mut(&piece[i], 0, offsetof(place, x));
        for (uint32_t r = 0; r < purr_rows_count(&piece[i]); r++) x[r] += 0.25f;
    }
    purr_rows_end(&piece[1]);
    purr_rows_end(&piece[0]);
    PURR_CHECK(*page(&t, 1, PLACE) == own);
    PURR_CHECK(place_at(&t, 16).x == 16.25f && place_at(&t, 23).x == 23.25f && place_at(&t, 24).x == 24.25f && place_at(&t, 31).x == 31.25f);
    PURR_CHECK(place_at(&snapshot, 16).x == 16.0f && place_at(&t, 15).x == 15.0f);

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(rows_of_a_system_that_runs_once_are_none)
{
    purr_rows rows;
    purr_rows_begin(&rows, NULL, NULL, 0, 0, 0, true, NULL, 0, NULL, "Once");
    PURR_CHECK(purr_rows_count(&rows) == 0 && purr_rows_entities(&rows) == NULL);
    purr_rows_end(&rows);
}

// Rows nothing wrote (purr/rows.h): what a system keeps "nothing to do here" by.
typedef struct kept_by {
    uint64_t content;
    uint64_t version;
    bool said;
} kept_by;

// What purr_rows_same says of chunk 1's x and y, and of its entities, for a system that takes `mut place`
static kept_by same_now(purr_table *t, purr_page **held, const size_t offset, const size_t bytes)
{
    purr_rows rows;
    purr_rows_begin(&rows, t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    kept_by k = {7, 7, false};
    k.said = purr_rows_same(&rows, 0, offset, bytes, &k.content, &k.version)
             && purr_rows_same(&rows, PURR_ROWS_ENTITIES, 0, 0, &k.content, &k.version);
    purr_rows_end(&rows);
    return k;
}

PURR_TEST(rows_say_what_they_hold_and_which_writing_it_is)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_page *held[HELD];
    purr_rows rows;
    // Nothing is said of rows that were written since they were last hashed, and the numbers stay as given
    kept_by k = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(!k.said && k.content == 7 && k.version == 7);
    const uint64_t world = purr_table_hash(1, &t, &columns);
    const kept_by first = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(first.said && first.content != 7 && first.version != 7);
    // Asked again, with nothing written: the same of both, and the numbers carry on from what they're given
    k = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(k.said && k.content == first.content && k.version == first.version);
    // Other fields are other numbers, and so is another chunk
    const kept_by hits = same_now(&t, held, offsetof(place, hits), 4);
    PURR_CHECK(hits.said && hits.content != first.content && hits.version != first.version);
    purr_rows_begin(&rows, &t, &columns, 0, 0, 16, true, writes, 3, held, "Write");
    kept_by other = {7, 7, false};
    other.said = purr_rows_same(&rows, 0, offsetof(place, x), 8, &other.content, &other.version)
                 && purr_rows_same(&rows, PURR_ROWS_ENTITIES, 0, 0, &other.content, &other.version);
    purr_rows_end(&rows);
    PURR_CHECK(other.said && other.content != first.content && other.version != first.version);

    // A field written with what it had, in a page the table alone has: nothing's said until the world is hashed
    // again, and then it holds the same and is another writing
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    float *x = purr_rows_floats_mut(&rows, 0, offsetof(place, x));
    x[3] = 19.0f;
    purr_rows_end(&rows);
    PURR_CHECK(!same_now(&t, held, offsetof(place, x), 8).said);
    PURR_CHECK(same_now(&t, held, offsetof(place, hits), 4).version == hits.version); // The field beside it wasn't written
    PURR_CHECK(purr_table_hash(1, &t, &columns) == world);
    const kept_by again = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(again.said && again.content == first.content && again.version != first.version);

    // With a snapshot sharing it, writing what was there leaves the snapshot's page, at the version it had
    purr_table_copy(&snapshot, &t, &columns);
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    x = purr_rows_floats_mut(&rows, 0, offsetof(place, x));
    x[3] = 19.0f;
    purr_rows_end(&rows);
    k = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(k.said && k.content == again.content && k.version == again.version);
    // A value that changes: other bytes, another writing. And changed back: the bytes it had, and a third writing
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    purr_rows_floats_mut(&rows, 0, offsetof(place, x))[3] = 99.0f;
    purr_rows_end(&rows);
    PURR_CHECK(!same_now(&t, held, offsetof(place, x), 8).said);
    PURR_CHECK(purr_table_hash(1, &t, &columns) != world);
    const kept_by changed = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(changed.said && changed.content != again.content && changed.version != again.version);
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    purr_rows_floats_mut(&rows, 0, offsetof(place, x))[3] = 19.0f;
    purr_rows_end(&rows);
    PURR_CHECK(purr_table_hash(1, &t, &columns) == world);
    const kept_by back = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(back.said && back.content == again.content && back.version != again.version && back.version != changed.version);
    // Set back to the snapshot, the rows are the writing the snapshot has: what was kept by it is found again
    purr_table_free(&t, &columns);
    purr_table_copy(&t, &snapshot, &columns);
    k = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(k.said && k.content == again.content && k.version == again.version);

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

PURR_TEST(rows_touched_are_another_writing_of_the_same_bytes)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_page *held[HELD];
    purr_rows rows;
    const uint64_t world = purr_table_hash(1, &t, &columns);
    const kept_by first = same_now(&t, held, offsetof(place, x), 8);
    PURR_REQUIRE(first.said);

    // In a page a snapshot shares: the table gets one of its own, though no byte changed, so that the snapshot's
    // rows are no longer the version the table's are
    purr_table_copy(&snapshot, &t, &columns);
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    purr_rows_touch(&rows, 0, offsetof(place, y));
    purr_rows_end(&rows);
    PURR_CHECK(apart(&t, &snapshot, 1) == 1 && *page(&t, 1, PLACE + 1) != *page(&snapshot, 1, PLACE + 1));
    PURR_CHECK(!same_now(&t, held, offsetof(place, x), 8).said);
    PURR_CHECK(same_now(&t, held, offsetof(place, x), 4).said); // x wasn't touched
    PURR_CHECK(purr_table_hash(1, &t, &columns) == world);
    const kept_by touched = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(touched.said && touched.content == first.content && touched.version != first.version);
    // The snapshot's are what they were
    purr_table was = {0};
    purr_table_copy(&was, &snapshot, &columns);
    const kept_by before = same_now(&was, held, offsetof(place, x), 8);
    PURR_CHECK(before.said && before.version == first.version);
    purr_table_free(&was, &columns);

    // After the run wrote the field with what it had, which alone would have left the snapshot's page: it's kept
    purr_table_free(&snapshot, &columns);
    purr_table_copy(&snapshot, &t, &columns);
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    float *y = purr_rows_floats_mut(&rows, 0, offsetof(place, y));
    y[2] = -18.0f;
    purr_rows_touch(&rows, 0, offsetof(place, y));
    PURR_CHECK(purr_rows_floats(&rows, 0, offsetof(place, y)) == y && y[2] == -18.0f && y[15] == -31.0f);
    purr_rows_end(&rows);
    PURR_CHECK(apart(&t, &snapshot, 1) == 1);
    // Past its 8 rows of 16, the last chunk's page of its own is zeros, as every page is
    purr_rows_begin(&rows, &t, &columns, 2, 0, 8, true, writes, 3, held, "Write");
    purr_rows_floats_mut(&rows, 0, offsetof(place, y))[0] = -32.0f;
    purr_rows_touch(&rows, 0, offsetof(place, y));
    purr_rows_end(&rows);
    const float *last = purr_table_column(&t, &columns, 2, PLACE + 1);
    PURR_CHECK(*page(&t, 2, PLACE + 1) != *page(&snapshot, 2, PLACE + 1) && last[7] == -39.0f);
    for (uint32_t i = 8; i < 16; i++) PURR_CHECK(last[i] == 0.0f);
    PURR_CHECK(purr_table_hash(1, &t, &columns) == world);
    const kept_by third = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(third.said && third.content == first.content && third.version != touched.version);

    // In a page the table alone has: in place, out of date, and another version once it's hashed
    purr_table_free(&snapshot, &columns);
    const purr_page *own = *page(&t, 1, PLACE + 1);
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    purr_rows_touch(&rows, 0, offsetof(place, y));
    purr_rows_end(&rows);
    PURR_CHECK(*page(&t, 1, PLACE + 1) == own && own->hashed == UINT32_MAX);
    PURR_CHECK(purr_table_hash(1, &t, &columns) == world);
    const kept_by fourth = same_now(&t, held, offsetof(place, x), 8);
    PURR_CHECK(fourth.said && fourth.content == first.content && fourth.version != third.version);

    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
}

// What purr_rows_lists_same says of chunk 1's lists (the label's first 8 bytes, as a list field is), with what
// purr_rows_same says of the field itself
static kept_by lists_now(purr_table *t)
{
    purr_rows rows;
    purr_rows_begin(&rows, t, &columns, 1, 0, 16, true, reads, 3, NULL, "Read");
    kept_by k = {7, 7, false};
    k.said = purr_rows_same(&rows, 1, offsetof(label, id), sizeof(purr_list), &k.content, &k.version);
    k.content = 7; // ...which the lists' pages have no part in: it's the version alone that's asked
    k.said = k.said && purr_rows_lists_same(&rows, 1, offsetof(label, id), &k.content);
    purr_rows_end(&rows);
    return k;
}

static void put_list(purr_table *t, const uint32_t row, const purr_list l)
{
    label of;
    purr_table_gather(t, &columns, row, LABEL, 4, 4, &of);
    memcpy(&of.id, &l, sizeof l);
    purr_table_scatter(t, &columns, row, LABEL, 4, 4, &of);
}

PURR_TEST(rows_say_which_writing_their_lists_are)
{
    purr_table t = {0};
    purr_entities entities = {0};
    static purr_heaps heap;
    purr_text_use(&heap, NULL);
    fill(&t, &entities, 40);
    // Chunk 1's rows: three short lists, one in chunks, and the rest empty
    purr_list lists[4] = {{0}};
    for (uint32_t k = 0; k < 4; k++) {
        const int32_t n = k == 3 ? 20000 : 8;
        for (int32_t i = 0; i < n; i++) *(int32_t *)purr_list_add(&lists[k], sizeof(int32_t), PURR_IN_MATCH) = i;
    }
    for (uint32_t row = 16; row < 32; row++) put_list(&t, row, row < 20 ? lists[row - 16] : (purr_list){0});
    purr_heaps_flush(&heap);

    // Nothing is said of lists whose pages were written since the heap was hashed, and the number stays as given
    (void)purr_table_hash(1, &t, &columns);
    kept_by k = lists_now(&t);
    PURR_CHECK(!k.said && k.content == 7);
    (void)purr_heaps_hash(1, &heap);
    const kept_by first = lists_now(&t);
    PURR_CHECK(first.said && first.content != 7);
    k = lists_now(&t);
    PURR_CHECK(k.said && k.content == first.content && k.version == first.version);

    // An element set where it is: the row is the writing it was, and the lists aren't
    *(int32_t *)purr_list_at_mut(lists[1], 3, sizeof(int32_t)) = 77;
    k = lists_now(&t);
    PURR_CHECK(!k.said && k.version == first.version);
    (void)purr_heaps_hash(1, &heap);
    const kept_by second = lists_now(&t);
    PURR_CHECK(second.said && second.version == first.version && second.content != first.content);
    // ...with what it had: another writing all the same
    *(int32_t *)purr_list_at_mut(lists[1], 3, sizeof(int32_t)) = 77;
    PURR_CHECK(!lists_now(&t).said);
    (void)purr_heaps_hash(1, &heap);
    const kept_by third = lists_now(&t);
    PURR_CHECK(third.said && third.content != second.content);
    // An element of the last chunk of the one in chunks, which is a page of its own
    *(int32_t *)purr_list_at_mut(lists[3], 19999, sizeof(int32_t)) = -1;
    PURR_CHECK(!lists_now(&t).said);
    (void)purr_heaps_hash(1, &heap);
    const kept_by fourth = lists_now(&t);
    PURR_CHECK(fourth.said && fourth.content != third.content && fourth.version == first.version);

    // A list that isn't the world's says nothing; the row was written to hold it, so the field doesn't either
    purr_list scratch = {0};
    *(int32_t *)purr_list_add(&scratch, sizeof(int32_t), PURR_IN_SCRATCH) = 1;
    put_list(&t, 25, scratch);
    (void)purr_table_hash(1, &t, &columns);
    purr_rows rows;
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, reads, 3, NULL, "Read");
    uint64_t version = 7;
    PURR_CHECK(!purr_rows_lists_same(&rows, 1, offsetof(label, id), &version) && version == 7);
    purr_rows_end(&rows);

    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
    purr_text_use(NULL, NULL);
    purr_heaps_free(&heap);
    memset(&heap, 0, sizeof heap);
}

// What purr_rows_list_run_same says of the run element `i` of `l` is in, from 7: 7 where it says nothing
static uint64_t run_now(const purr_list l, const int32_t i)
{
    purr_list_cache run = {0};
    uint64_t version = 7;
    PURR_CHECK(purr_list_cached_at(&run, l, i, sizeof(int32_t)) != NULL);
    const bool said = purr_rows_list_run_same(&run, &version);
    PURR_CHECK(said == (version != 7));
    return version;
}

// Which writing a page is, for what a system looks at every tick that isn't a run's rows: the entity table's
// slots, and the run of a singleton's list a cache holds (purr/rows.h)
PURR_TEST(a_page_and_a_lists_run_say_which_writing_they_are)
{
    purr_table t = {0};
    purr_entities entities = {0};
    static purr_heaps heap;
    purr_text_use(&heap, NULL);
    fill(&t, &entities, 40);

    // The entity table's slots: nothing is said until they're hashed, the number given left as it was; then the
    // same number every time, and another once they're written, though they hold what they held
    purr_page *slots = entities.page[0];
    uint64_t version = 7;
    PURR_CHECK(!purr_rows_page_same(slots, &version) && version == 7);
    PURR_CHECK(!purr_rows_page_same(NULL, &version) && version == 7);
    const uint64_t held = purr_entities_hash(1, &entities);
    uint64_t first = 7;
    uint64_t again = 7;
    PURR_CHECK(purr_rows_page_same(slots, &first) && first != 7);
    PURR_CHECK(purr_rows_page_same(slots, &again) && again == first);
    uint64_t from = 8; // Carried on from another number, it's another
    PURR_CHECK(purr_rows_page_same(slots, &from) && from != first);
    purr_page_dirty(slots);
    PURR_CHECK(!purr_rows_page_same(slots, &version) && version == 7);
    PURR_CHECK(purr_entities_hash(1, &entities) == held);
    uint64_t second = 7;
    PURR_CHECK(purr_rows_page_same(slots, &second) && second != first);

    // A list in chunks and a short one: each run by the page its elements are in
    purr_list big = {0};
    purr_list small = {0};
    for (int32_t i = 0; i < 20000; i++) *(int32_t *)purr_list_add(&big, sizeof(int32_t), PURR_IN_MATCH) = i;
    for (int32_t i = 0; i < 8; i++) *(int32_t *)purr_list_add(&small, sizeof(int32_t), PURR_IN_MATCH) = i;
    purr_list beside = {0}; // Another short one, made next: its elements are in the page the first's are in
    for (int32_t i = 0; i < 8; i++) *(int32_t *)purr_list_add(&beside, sizeof(int32_t), PURR_IN_MATCH) = i;
    purr_heaps_flush(&heap);
    const int32_t per = (int32_t)(PURR_LIST_CHUNK / sizeof(int32_t));
    PURR_CHECK(run_now(big, 0) == 7 && run_now(small, 0) == 7); // Written since the heap was hashed
    (void)purr_heaps_hash(1, &heap);
    const uint64_t runs[3] = {run_now(big, 0), run_now(big, per), run_now(small, 0)};
    PURR_CHECK(runs[0] != 7 && runs[1] != 7 && runs[2] != 7 && runs[0] != runs[1] && runs[0] != runs[2] && runs[1] != runs[2]);
    // Two runs in one page are two numbers, by where in it each starts
    PURR_CHECK(purr_handle_offset(beside.at) >> PURR_HEAP_PAGE_SHIFT == purr_handle_offset(small.at) >> PURR_HEAP_PAGE_SHIFT);
    PURR_CHECK(run_now(beside, 0) != 7 && run_now(beside, 0) != runs[2]);
    // ...the same from any element of the run, and every time
    PURR_CHECK(run_now(big, per - 1) == runs[0] && run_now(big, per + 5) == runs[1] && run_now(small, 7) == runs[2]);
    // An element of the second chunk set, to what it held: that run says nothing until the heap is hashed, and is
    // another writing after; the first chunk's, a page of its own, is the writing it was
    *(int32_t *)purr_list_at_mut(big, per + 3, sizeof(int32_t)) = per + 3;
    PURR_CHECK(run_now(big, per) == 7 && run_now(big, 0) == runs[0]);
    (void)purr_heaps_hash(1, &heap);
    const uint64_t then = run_now(big, per);
    PURR_CHECK(then != 7 && then != runs[1] && run_now(big, 0) == runs[0]);

    // A cache with no run says nothing, and so does one found before the heap moved a block (the short list's,
    // which grows into another)
    purr_list_cache none = {0};
    PURR_CHECK(!purr_rows_list_run_same(&none, &version) && version == 7);
    purr_list_cache was = {0};
    PURR_REQUIRE(purr_list_cached_at(&was, small, 0, sizeof(int32_t)) != NULL);
    uint64_t before = 7;
    PURR_CHECK(purr_rows_list_run_same(&was, &before) && before == run_now(small, 0));
    for (int32_t i = 8; i < 600; i++) *(int32_t *)purr_list_add(&small, sizeof(int32_t), PURR_IN_MATCH) = i;
    purr_heaps_flush(&heap);
    (void)purr_heaps_hash(1, &heap);
    PURR_CHECK(!purr_rows_list_run_same(&was, &version) && version == 7);
    // ...and a list that isn't a world's has no run to keep
    purr_list scratch = {0};
    *(int32_t *)purr_list_add(&scratch, sizeof(int32_t), PURR_IN_SCRATCH) = 1;
    purr_list_cache of_scratch = {0};
    PURR_REQUIRE(purr_list_cached_at(&of_scratch, scratch, 0, sizeof(int32_t)) != NULL);
    PURR_CHECK(!purr_rows_list_run_same(&of_scratch, &version) && version == 7);

    purr_table_free(&t, &columns);
    purr_entities_free(&entities);
    purr_text_use(NULL, NULL);
    purr_heaps_free(&heap);
    memset(&heap, 0, sizeof heap);
}

static void write_y(purr_table *t, purr_page **held, const uint32_t chunk, const float value)
{
    purr_rows rows;
    purr_rows_begin(&rows, t, &columns, chunk, 0, 16, true, writes, 3, held, "Write");
    purr_rows_floats_mut(&rows, 0, offsetof(place, y))[3] = value;
    purr_rows_end(&rows);
}

// A mark of a run's fields, for a later system of the tick to ask whether anything wrote them since (purr/rows.h,
// The same rows, later in the tick)
PURR_TEST(a_mark_holds_until_its_rows_are_written)
{
    purr_table t = {0};
    purr_table snapshot = {0};
    purr_entities entities = {0};
    fill(&t, &entities, 40);
    purr_page *held[HELD];
    purr_rows rows;
    purr_rows_mark mark = {0};
    purr_rows_mark both = {0};
    // Nothing is said of rows written since they were last hashed: no mark is made, and one that never was holds
    // nothing
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    PURR_CHECK(!purr_rows_mark_of(&rows, 0, offsetof(place, y), 4, &mark) && !mark.table);
    purr_rows_end(&rows);
    PURR_CHECK(!purr_rows_mark_holds(&mark));
    const uint64_t world = purr_table_hash(1, &t, &columns);
    // Of y, and of x and y, of chunk 1: by a piece of the chunk as by all of it, as the numbers are
    purr_rows_begin(&rows, &t, &columns, 1, 4, 4, false, reads, 3, NULL, "Read");
    PURR_REQUIRE(purr_rows_mark_of(&rows, 0, offsetof(place, y), 4, &mark));
    PURR_REQUIRE(purr_rows_mark_of(&rows, 0, offsetof(place, x), 8, &both));
    purr_rows_end(&rows);
    PURR_CHECK(mark.table == &t && mark.chunk == 1 && mark.columns == COLUMNS && mark.first == PLACE + 1 && mark.lanes == 1);
    PURR_CHECK(both.first == PLACE && both.lanes == 2 && both.version != mark.version);
    PURR_CHECK(purr_rows_mark_holds(&mark) && purr_rows_mark_holds(&both));
    // The field beside it written, and the same field of another chunk: y's mark holds, and not the one of both
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    purr_rows_floats_mut(&rows, 0, offsetof(place, x))[3] = 19.0f;
    purr_rows_end(&rows);
    write_y(&t, held, 0, 5.0f);
    PURR_CHECK(purr_rows_mark_holds(&mark) && !purr_rows_mark_holds(&both));
    // The field written with what it held, in a page the table alone has: no longer, in this tick or once the
    // world is hashed, when the rows are another version
    write_y(&t, held, 1, -19.0f);
    PURR_CHECK(!purr_rows_mark_holds(&mark));
    (void)purr_table_hash(1, &t, &columns);
    PURR_CHECK(!purr_rows_mark_holds(&mark));
    // ...and touched, which changes no byte
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    PURR_REQUIRE(purr_rows_mark_of(&rows, 0, offsetof(place, y), 4, &mark));
    PURR_CHECK(purr_rows_mark_holds(&mark));
    purr_rows_touch(&rows, 0, offsetof(place, y));
    purr_rows_end(&rows);
    PURR_CHECK(!purr_rows_mark_holds(&mark));
    (void)purr_table_hash(1, &t, &columns);
    // In a page a snapshot shares, a write of what was there leaves the page the snapshot's, the writing it was:
    // the mark holds. Another value doesn't, and neither does a touch
    purr_table_copy(&snapshot, &t, &columns);
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    PURR_REQUIRE(purr_rows_mark_of(&rows, 0, offsetof(place, y), 4, &mark));
    purr_rows_end(&rows);
    write_y(&t, held, 1, -19.0f);
    PURR_CHECK(purr_rows_mark_holds(&mark));
    write_y(&t, held, 1, -20.0f);
    PURR_CHECK(!purr_rows_mark_holds(&mark));
    write_y(&t, held, 1, -19.0f);
    PURR_CHECK(purr_table_hash(1, &t, &columns) != world); // Chunk 0's y is 5 now
    purr_table_free(&snapshot, &columns);
    purr_table_copy(&snapshot, &t, &columns);
    purr_rows_begin(&rows, &t, &columns, 1, 0, 16, true, writes, 3, held, "Write");
    PURR_REQUIRE(purr_rows_mark_of(&rows, 0, offsetof(place, y), 4, &mark));
    purr_rows_touch(&rows, 0, offsetof(place, y));
    purr_rows_end(&rows);
    PURR_CHECK(!purr_rows_mark_holds(&mark));
    (void)purr_table_hash(1, &t, &columns);

    // The entities of the last chunk, which has 8 rows of 16. One that comes writes its row. The last one's leaving
    // writes nothing, and the mark doesn't say which rows the chunk has: it's for the tick, where none comes or goes
    purr_rows_mark who = {0};
    purr_rows_begin(&rows, &t, &columns, 2, 0, 8, true, reads, 3, NULL, "Read");
    PURR_REQUIRE(purr_rows_mark_of(&rows, PURR_ROWS_ENTITIES, 0, 0, &who));
    purr_rows_end(&rows);
    PURR_CHECK(who.first == 0 && who.lanes == 1 && purr_rows_mark_holds(&who));
    const purr_entity e = purr_entity_create(&entities);
    const uint32_t row = purr_table_add(&t, &columns);
    *(purr_entity *)purr_table_cell(&t, &columns, row, 0) = e;
    PURR_CHECK(row == 40 && !purr_rows_mark_holds(&who));
    (void)purr_table_hash(1, &t, &columns);
    purr_rows_begin(&rows, &t, &columns, 2, 0, 9, true, reads, 3, NULL, "Read");
    PURR_REQUIRE(purr_rows_mark_of(&rows, PURR_ROWS_ENTITIES, 0, 0, &who));
    purr_rows_end(&rows);
    purr_table_remove(&t, &columns, 40, &entities, 0);
    PURR_CHECK(purr_rows_mark_holds(&who));
    // One that leaves from among the others leaves a hole where its entity was, which is a write
    purr_table_remove(&t, &columns, 34, &entities, 0);
    PURR_CHECK(!purr_rows_mark_holds(&who));
    (void)purr_table_hash(1, &t, &columns);
    purr_rows_begin(&rows, &t, &columns, 2, 0, 8, true, reads, 3, NULL, "Read");
    PURR_REQUIRE(purr_rows_mark_of(&rows, PURR_ROWS_ENTITIES, 0, 0, &who));
    purr_rows_end(&rows);
    PURR_CHECK(purr_rows_mark_holds(&who));
    // A chunk the table let go has no rows to be the same
    for (uint32_t last = 39; last >= 32; last--) {
        if (last != 34) purr_table_remove(&t, &columns, last, &entities, 0);
    }
    PURR_REQUIRE(t.chunks == 2 && t.count == 32);
    PURR_CHECK(!purr_rows_mark_holds(&who));

    purr_table_free(&t, &columns);
    purr_table_free(&snapshot, &columns);
    purr_entities_free(&entities);
}

// A page's version (purr/page.h): the number of the hash that made its hash, whole from the half the page keeps
PURR_TEST(a_pages_version_is_the_number_of_its_hash)
{
    purr_page *a = purr_page_new(256);
    purr_page *b = purr_page_new(256);
    (void)purr_page_hash(a, 256);
    const uint64_t first = purr_page_version(a);
    PURR_CHECK(first == purr_page_versions && first != 0);
    (void)purr_page_hash(b, 256);
    PURR_CHECK(purr_page_version(b) == first + 1 && purr_page_version(a) == first); // The same bytes, another version
    (void)purr_page_hash(a, 256);
    PURR_CHECK(purr_page_version(a) == first); // Hashed already: the hash it has is the one it had
    purr_page_dirty(a);
    (void)purr_page_hash(a, 256);
    PURR_CHECK(purr_page_version(a) == first + 2);
    // A copy is out of date, and its first hash is a version of its own
    purr_page *copy = purr_page_copy(a, 1, 256);
    PURR_CHECK(copy->hashed == UINT32_MAX);
    (void)purr_page_hash(copy, 256);
    PURR_CHECK(purr_page_version(copy) == first + 3 && copy->hash == a->hash);
    // Past 2^32 hashes the count's low half comes round. A page hashed then has the whole number; one hashed
    // 2^32 hashes before it, with the same low half, no longer reads as the version it was kept by (the work
    // again, for whoever kept something by it), and reads as the other's: a version goes with its page
    const uint64_t kept = purr_page_versions;
    PURR_CHECK(purr_page_version(copy) == kept);
    purr_page_versions = kept + (UINT64_C(1) << 32) - 1;
    purr_page_dirty(b);
    (void)purr_page_hash(b, 256);
    PURR_CHECK(b->version == copy->version && purr_page_version(b) == kept + (UINT64_C(1) << 32));
    PURR_CHECK(purr_page_version(copy) != kept && purr_page_version(copy) == purr_page_version(b) && copy != b);
    purr_page_versions = kept + 1;
    purr_page_release(a, 1);
    purr_page_release(b, 1);
    purr_page_release(copy, 1);
}

// Table-driven sparse filters in purr_rows_span_next and purr_rows_place match a direct per-row check
static const uint32_t sparse_sizes[] = {sizeof(purr_entity), 4, 1, 1};
static const purr_columns sparse_cols = {4, 6, sparse_sizes}; // 64 rows per chunk: entities, int32 val, sparse A, sparse B

typedef struct sparse_world {
    purr_table table;
} sparse_world;

static void sparse_admits_1_without(const void *world, const uint32_t chunk, const uint32_t count, uint64_t *bits)
{
    const sparse_world *w = world;
    const uint8_t *a = purr_table_column(&w->table, &sparse_cols, chunk, 2);
    for (uint32_t i = 0; i < count; i++) {
        if (!a[i]) bits[i >> 6] |= UINT64_C(1) << (i & 63u);
    }
}

static void sparse_admits_2_mixed(const void *world, const uint32_t chunk, const uint32_t count, uint64_t *bits)
{
    const sparse_world *w = world;
    const uint8_t *a = purr_table_column(&w->table, &sparse_cols, chunk, 2);
    const uint8_t *b = purr_table_column(&w->table, &sparse_cols, chunk, 3);
    for (uint32_t i = 0; i < count; i++) {
        if (!a[i] && b[i]) bits[i >> 6] |= UINT64_C(1) << (i & 63u);
    }
}

PURR_TEST(rows_span_next_matches_per_row_filter)
{
    purr_entities entities = {0};
    purr_table t = {0};
    // 4 chunks of 64 rows: chunk 0 all-zero A, chunk 1 all-nonzero A, chunk 2 alternating, chunk 3 pseudo-random
    uint32_t rng = 0x12345678u;
    for (uint32_t i = 0; i < 256u; i++) {
        const purr_entity e = purr_entity_create(&entities);
        const uint32_t row = purr_table_add(&t, &sparse_cols);
        *(purr_entity *)purr_table_cell(&t, &sparse_cols, row, 0) = e;
        *(int32_t *)purr_table_cell(&t, &sparse_cols, row, 1) = (int32_t)i;
        const uint32_t c = i >> 6;
        rng = rng * 1664525u + 1013904223u;
        uint8_t va = c == 0 ? 0u : c == 1 ? 1u : c == 2 ? (uint8_t)(i & 1u) : (uint8_t)((rng >> 24) % 3u == 0u);
        uint8_t vb = c == 0 ? 1u : c == 1 ? 0u : c == 2 ? (uint8_t)((i >> 1) & 1u) : (uint8_t)((rng >> 16) & 1u);
        *(uint8_t *)purr_table_cell(&t, &sparse_cols, row, 2) = va;
        *(uint8_t *)purr_table_cell(&t, &sparse_cols, row, 3) = vb;
        purr_entity_set_location(&entities, e, (purr_location){0, row});
    }

    const purr_rows_sparse cases[][2] = {
        {{2, 0}, {UINT16_MAX, 0}}, // 1 filter: without A
        {{2, 1}, {UINT16_MAX, 0}}, // 1 filter: with A
        {{UINT16_MAX, 0}, {UINT16_MAX, 0}}, // sentinel: no filter
        {{2, 0}, {3, 1}}, // 2 filters: without A, with B
        {{2, 1}, {3, 0}}, // 2 filters: with A, without B
        {{2, 0}, {3, 0}}, // 2 filters: without A, without B
        {{2, 1}, {3, 1}}, // 2 filters: with A, with B
    };
    const uint32_t counts[] = {1, 1, 1, 2, 2, 2, 2};

    for (uint32_t ci = 0; ci < sizeof counts / sizeof *counts; ci++) {
        for (uint32_t c = 0; c < 4u; c++) {
            const uint8_t *a = purr_table_column(&t, &sparse_cols, c, 2);
            const uint8_t *b = purr_table_column(&t, &sparse_cols, c, 3);
            const uint32_t bounds[][2] = {{0, 64}, {5, 59}, {17, 18}, {0, 1}, {63, 64}};
            for (uint32_t bi = 0; bi < sizeof bounds / sizeof *bounds; bi++) {
                const uint32_t from = bounds[bi][0], to = bounds[bi][1];
                uint64_t got_mask = 0u, want_mask = 0u;
                for (uint32_t r = from; r < to; r++) {
                    bool ok = true;
                    for (uint32_t f = 0; f < counts[ci]; f++) {
                        if (cases[ci][f].column == UINT16_MAX) continue;
                        const uint8_t v = cases[ci][f].column == 2 ? a[r] : b[r];
                        if ((v != 0u) != (cases[ci][f].need != 0u)) ok = false;
                    }
                    if (ok) want_mask |= UINT64_C(1) << r;
                }
                uint32_t scan = from, rfrom = 0, rto = 0, prev_to = from;
                bool first = true;
                while (purr_rows_span_next(&t, &sparse_cols, c, cases[ci], counts[ci], &scan, to, &rfrom, &rto)) {
                    PURR_CHECK(rfrom >= from && rfrom < rto && rto <= to);
                    if (!first) PURR_CHECK(rfrom > prev_to); // Spans are maximal (no adjacent unmerged runs)
                    first = false;
                    prev_to = rto;
                    for (uint32_t r = rfrom; r < rto; r++) got_mask |= UINT64_C(1) << r;
                }
                PURR_CHECK(got_mask == want_mask);
            }
        }
    }

    purr_table_free(&t, &sparse_cols);
    purr_entities_free(&entities);
}

PURR_TEST(rows_walk_sparse_filters_match_admits)
{
    purr_entities entities = {0};
    sparse_world w = {0};
    uint32_t rng = 0x9e3779b9u;
    // 4 chunks of 64 rows: all-pass, none-pass, mixed, and mixed-with-holes
    for (uint32_t i = 0; i < 256u; i++) {
        const purr_entity e = purr_entity_create(&entities);
        const uint32_t row = purr_table_add(&w.table, &sparse_cols);
        *(purr_entity *)purr_table_cell(&w.table, &sparse_cols, row, 0) = e;
        *(int32_t *)purr_table_cell(&w.table, &sparse_cols, row, 1) = (int32_t)i;
        const uint32_t c = i >> 6;
        rng = rng * 1664525u + 1013904223u;
        uint8_t va = c == 0 ? 0u : c == 1 ? 1u : (uint8_t)((rng >> 24) & 1u);
        uint8_t vb = c == 0 ? 1u : c == 1 ? 0u : (uint8_t)((rng >> 16) & 1u);
        *(uint8_t *)purr_table_cell(&w.table, &sparse_cols, row, 2) = va;
        *(uint8_t *)purr_table_cell(&w.table, &sparse_cols, row, 3) = vb;
        purr_entity_set_location(&entities, e, (purr_location){0, row});
    }
    // Create holes in chunk 0 (all-pass chunk with holes) and chunk 3 (mixed chunk with holes)
    purr_table_remove(&w.table, &sparse_cols, 10u, &entities, 0);
    purr_table_remove(&w.table, &sparse_cols, 200u, &entities, 0);
    purr_table_remove(&w.table, &sparse_cols, 205u, &entities, 0);

    const purr_rows_component comp[] = {{1, 4, -1}};
    const purr_rows_sparse f1[] = {{2, 0}};
    const purr_rows_sparse f2[] = {{2, 0}, {3, 1}};
    const purr_rows_sparse_slice s1[] = {{0u, 1u}};
    const purr_rows_sparse_slice s2[] = {{0u, 2u}};
    const purr_rows_place cb_places[2] = {
        {0, (uint32_t)offsetof(sparse_world, table), &sparse_cols, comp, sparse_admits_1_without},
        {0, (uint32_t)offsetof(sparse_world, table), &sparse_cols, comp, sparse_admits_2_mixed},
    };
    const purr_rows_place tbl_place = {0, (uint32_t)offsetof(sparse_world, table), &sparse_cols, comp, NULL};

    for (uint32_t mode = 0; mode < 2u; mode++) {
        uint64_t seen_cb[4] = {0}, seen_tbl[4] = {0};
        uint64_t as_cb[4] = {0}, as_tbl[4] = {0};
        for (int pass = 0; pass < 2; pass++) {
            purr_rows_walk walk;
            purr_rows rows;
            if (pass) {
                purr_rows_walk_begin_filtered(&walk, &w, &entities, &tbl_place, 1, 1, NULL, "SparseTest",
                                              mode ? f2 : f1, mode ? s2 : s1);
            } else {
                purr_rows_walk_begin(&walk, &w, &entities, &cb_places[mode], 1, 1, NULL, "SparseTest");
            }
            while (purr_rows_walk_next(&walk, &rows)) {
                if (purr_rows_asked(&rows)) {
                    (pass ? as_tbl : as_cb)[rows.chunk] = rows.admitted_as;
                    purr_rows_all_due(&rows);
                    continue;
                }
                const int32_t *vals = purr_rows_ints(&rows, 0, 0);
                for (uint32_t i = 0; i < purr_rows_count(&rows); i++) {
                    const uint32_t idx = (uint32_t)vals[i];
                    (pass ? seen_tbl : seen_cb)[idx >> 6] |= UINT64_C(1) << (idx & 63u);
                }
            }
        }
        for (uint32_t c = 0; c < 4u; c++) {
            PURR_CHECK(as_cb[c] == as_tbl[c]);
            PURR_CHECK(seen_cb[c] == seen_tbl[c]);
        }
    }

    purr_table_free(&w.table, &sparse_cols);
    purr_entities_free(&entities);
}
