#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

extern int32_t grids_visits; // grids_c.c: cells Glow ran for

static purr_world world;
static purr_world other;

static int32_t cell(const purr_world *w, const int32_t x, const int32_t y)
{
    const int32_t *c = purr_grid_read(&w->heap, w->Field.cells, x, y, 0, &purr_shape_Grid2_int);
    return c ? *c : 0;
}

// How high the column's ones are, all together: less each tick one falls.
static int32_t height(const purr_world *w)
{
    int32_t sum = 0;
    for (int32_t y = 0; y < 100; y++) sum += y * cell(w, 10, y);
    return sum;
}

static void ticks(purr_world *w, const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

PURR_TEST(grids_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    ticks(&world, 3);
    const Tally *t = &world.Results.tally;
    if (t->firstFailure) printf("    check %d failed\n", (int)t->firstFailure);
    PURR_CHECK(t->checks == 14);
    PURR_CHECK(t->passed == t->checks);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
}

// A parallel loop's blocks move cells across chunks' edges: the column falls
// through the chunk below and lands on the floor, whole.
PURR_TEST(grids_parallel_loop_moves_across_chunks)
{
    purr_world_init(&world, 1.0f);
    ticks(&world, 90);
    int ones = 0;
    for (int32_t y = 0; y < 100; y++) {
        for (int32_t x = 0; x < 200; x++) ones += cell(&world, x, y) == 1;
    }
    PURR_CHECK(ones == 10);
    for (int32_t y = 0; y < 10; y++) PURR_CHECK(cell(&world, 10, y) == 1);
    PURR_CHECK(cell(&world, 10, 10) == 0);
    purr_world_free(&world);
}

// A parallel loop goes through every cell within the grid's size, once a tick:
// none before the first tick gives the lamps a size, and 5 by 5 after.
PURR_TEST(grids_parallel_loop_steps)
{
    grids_visits = 0;
    purr_world_init(&world, 1.0f);
    ticks(&world, 12);
    PURR_CHECK(grids_visits == 11 * 25);
    const int32_t *lamp = purr_grid_read(&world.heap, world.Field.lamps, 4, 4, 0, &purr_shape_Grid2_int);
    PURR_CHECK(lamp && *lamp == 3);
    purr_world_free(&world);
}

PURR_TEST(grids_3d)
{
    purr_world_init(&world, 1.0f);
    ticks(&world, 3);
    const Voxel *v = purr_grid_read(&world.heap, world.Field.blocks, 100, 200, -300, &purr_shape_Grid3_Voxel);
    PURR_CHECK(v && *v == Voxel_Stone);
    v = purr_grid_read(&world.heap, world.Field.blocks, 1, -2, 3, &purr_shape_Grid3_Voxel);
    PURR_CHECK(v && *v == Voxel_Stone);
    PURR_CHECK(!purr_grid_read(&world.heap, world.Field.blocks, 5000, 5000, 5000, &purr_shape_Grid3_Voxel));
    purr_world_free(&world);
}

// A snapshot keeps its cells as they were, and a world packed and unpacked
// goes on the same.
PURR_TEST(grids_snapshot_and_pack)
{
    purr_world_init(&world, 1.0f);
    ticks(&world, 3);
    purr_world_copy(&other, &world);
    const int32_t before = height(&other);
    ticks(&world, 5);
    PURR_CHECK(height(&other) == before);
    PURR_CHECK(height(&world) < before);
    purr_world_free(&other);

    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&other, bytes, size));
    PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&world));
    ticks(&world, 70);
    ticks(&other, 70);
    PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&world));
    PURR_CHECK(cell(&other, 10, 0) == 1);
    free(bytes);
    purr_world_free(&world);
    purr_world_free(&other);
}
