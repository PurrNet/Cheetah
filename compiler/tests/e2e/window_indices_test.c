#include "game.h"
#include "purr_test.h"

static purr_world world, before;

static int32_t read_cell(const purr_world *w, const purr_grid cells, const purr_grid_shape *shape,
                         const int32_t x, const int32_t y, const int32_t z)
{
    const int32_t *value = purr_grid_read(&w->heap, cells, x, y, z, shape);
    return value ? *value : 0;
}

static void seed_cell(purr_grid *cells, const purr_grid_shape *shape, const int32_t x, const int32_t y,
                      const int32_t z, const int32_t value, const uint32_t where)
{
    purr_text_use(&world.heap, NULL);
    int32_t *out = purr_grid_poke(cells, x, y, z, shape, true, where);
    *out = value;
}

PURR_TEST(window_indices_finite_edges_and_partial_blocks)
{
    purr_world_init(&world, 1.0f);
    for (int32_t y = 0; y < 71; y++) {
        for (int32_t x = 0; x < 133; x++) seed_cell(&world.Plane.cells, &purr_shape_Grid2_int, x, y, 0, 1 + x + y * 137, PURR_WHERE_Plane);
    }
    for (int32_t z = 0; z < 19; z++) {
        for (int32_t y = 0; y < 21; y++) {
            for (int32_t x = 0; x < 35; x++) {
                seed_cell(&world.Volume.cells, &purr_shape_Grid3_int, x, y, z, 1 + x + y * 37 + z * 809, PURR_WHERE_Volume);
            }
        }
    }
    purr_world_copy(&before, &world);
    purr_world_tick(&world);
    for (int32_t y = 0; y < 71; y++) {
        for (int32_t x = 0; x < 133; x++) {
            int32_t expected = read_cell(&before, before.Plane.cells, &purr_shape_Grid2_int, x, y, 0);
            if (x >= 1 && y >= 1 && x % 3 == 1 && y % 2 == 1 && x + 2 < 133 && y + 1 < 71) {
                expected = read_cell(&before, before.Plane.cells, &purr_shape_Grid2_int, x - 1, y, 0)
                         + read_cell(&before, before.Plane.cells, &purr_shape_Grid2_int, x + 3, y + 2, 0) + x + y;
            } else if (x >= 3 && y >= 2 && x % 3 == 0 && y % 2 == 0) {
                expected = read_cell(&before, before.Plane.cells, &purr_shape_Grid2_int, x - 3, y - 2, 0) - (x - 2);
            }
            PURR_CHECK(read_cell(&world, world.Plane.cells, &purr_shape_Grid2_int, x, y, 0) == expected);
        }
    }
    for (int32_t z = 0; z < 19; z++) {
        for (int32_t y = 0; y < 21; y++) {
            for (int32_t x = 0; x < 35; x++) {
                int32_t expected = read_cell(&before, before.Volume.cells, &purr_shape_Grid3_int, x, y, z);
                if (x % 2 == 1 && y % 3 == 2 && z % 2 == 1 && x + 1 < 35 && y + 2 < 21 && z + 1 < 19) {
                    expected = read_cell(&before, before.Volume.cells, &purr_shape_Grid3_int, x - 1, y - 1, z - 1)
                             + read_cell(&before, before.Volume.cells, &purr_shape_Grid3_int, x + 2, y + 3, z + 2)
                             + x + y * 10 + z * 100;
                } else if (x >= 2 && y >= 4 && z >= 2 && x % 2 == 0 && y % 3 == 1 && z % 2 == 0) {
                    expected = read_cell(&before, before.Volume.cells, &purr_shape_Grid3_int, x - 2, y - 2, z - 2) - (z - 1);
                }
                PURR_CHECK(read_cell(&world, world.Volume.cells, &purr_shape_Grid3_int, x, y, z) == expected);
            }
        }
    }
    PURR_CHECK(read_cell(&before, before.Plane.cells, &purr_shape_Grid2_int, 64, 65, 0) == 1 + 64 + 65 * 137);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&before);
    purr_world_free(&world);
}

PURR_TEST(window_indices_open_negative_and_sparse_tiles)
{
    purr_world_init(&world, 1.0f);
    const int32_t positions[][2] = {{-65, -16}, {-63, -13}, {65, 68}, {-66, -17}, {-66, -16}, {64, 68}};
    for (uint32_t i = 0; i < sizeof positions / sizeof positions[0]; i++) {
        seed_cell(&world.Open.cells, &purr_shape_Grid2_int, positions[i][0], positions[i][1], 0, 100 + (int32_t)i, PURR_WHERE_Open);
    }
    purr_world_copy(&before, &world);
    purr_world_tick(&world);
    // Whole blocks, including ones starting before negative chunks and sparse
    // tiles: only a nonzero first cell writes, and the rest retain old values.
    for (int32_t y = -132; y <= 132; y++) {
        for (int32_t x = -132; x <= 132; x++) {
            int32_t expected = read_cell(&before, before.Open.cells, &purr_shape_Grid2_int, x, y, 0);
            if ((x - 1) % 2 == 0 && (y - 2) % 3 == 0 && expected) {
                expected = read_cell(&before, before.Open.cells, &purr_shape_Grid2_int, x - 1, y - 1, 0)
                         + read_cell(&before, before.Open.cells, &purr_shape_Grid2_int, x + 2, y + 3, 0) + x + y;
            } else if ((x - 2) % 2 == 0 && (y - 4) % 3 == 0
                       && read_cell(&before, before.Open.cells, &purr_shape_Grid2_int, x - 1, y - 2, 0)) {
                expected = read_cell(&before, before.Open.cells, &purr_shape_Grid2_int, x - 2, y - 2, 0) - (x - 1);
            }
            PURR_CHECK(read_cell(&world, world.Open.cells, &purr_shape_Grid2_int, x, y, 0) == expected);
        }
    }
    PURR_CHECK(read_cell(&before, before.Open.cells, &purr_shape_Grid2_int, -65, -16, 0) == 100);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&before);
    purr_world_free(&world);
}

PURR_TEST(window_indices_large_origins_keep_wrapping_position_arithmetic)
{
    purr_world_init(&world, 1.0f);
    // These are block starts near both int limits, with room for their halos.
    // Adding x and y in the step wraps; addressing its window must stay local.
    const int32_t high_x = 2147483519, high_y = 2147483522;
    const int32_t low_x = -2147483519, low_y = -2147483521;
    seed_cell(&world.Open.cells, &purr_shape_Grid2_int, high_x, high_y, 0, 7, PURR_WHERE_Open);
    seed_cell(&world.Open.cells, &purr_shape_Grid2_int, low_x, low_y, 0, 9, PURR_WHERE_Open);
    purr_world_copy(&before, &world);
    purr_world_tick(&world);
    PURR_CHECK(read_cell(&world, world.Open.cells, &purr_shape_Grid2_int, high_x, high_y, 0) == -255);
    PURR_CHECK(read_cell(&world, world.Open.cells, &purr_shape_Grid2_int, low_x, low_y, 0) == 256);
    PURR_CHECK(read_cell(&world, world.Open.cells, &purr_shape_Grid2_int, high_x + 1, high_y + 2, 0) == -high_x);
    PURR_CHECK(read_cell(&world, world.Open.cells, &purr_shape_Grid2_int, low_x + 1, low_y + 2, 0) == -low_x);
    PURR_CHECK(read_cell(&before, before.Open.cells, &purr_shape_Grid2_int, high_x, high_y, 0) == 7);
    PURR_CHECK(read_cell(&before, before.Open.cells, &purr_shape_Grid2_int, low_x, low_y, 0) == 9);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&before);
    purr_world_free(&world);
}
