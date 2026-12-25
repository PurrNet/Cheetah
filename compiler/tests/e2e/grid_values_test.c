#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world other;
static purr_world decoded;
static purr_local local;

static int32_t height(const purr_world *w, const int32_t x, const int32_t y)
{
    const int32_t *c = purr_grid_read(&w->heap, w->Terrain.heights, x, y, 0, &purr_shape_Grid2_int);
    return c ? *c : 0;
}

PURR_TEST(grid_values_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const Tally *t = &world.Results.tally;
    if (t->firstFailure) printf("    check %d failed\n", (int)t->firstFailure);
    PURR_CHECK(t->checks == 17);
    PURR_CHECK(t->passed == t->checks);
    PURR_CHECK(purr_scratch_mark() == 0); // A local's grid is the scratch area's, gone with the system
    // The field's own cells, in the world's heap, as a host reads them
    PURR_CHECK(height(&world, 2, 2) == 202 && height(&world, 0, 0) == 9);
    purr_world_free(&world);
}

// A copy and a packed world have the field's cells, which are the world's own
PURR_TEST(grid_values_fields_snapshot)
{
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    purr_world_copy(&other, &world);
    PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&world));
    PURR_CHECK(height(&other, 1, 2) == 201);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&decoded) == purr_world_hash(&world));
    PURR_CHECK(height(&decoded, 2, 0) == 9);
    purr_world_free(&decoded);
    purr_world_free(&other);
    purr_world_free(&world);
}

PURR_TEST(grid_values_in_views)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    purr_views views = {0};
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.total == 615);
    purr_local_free(&local);
    purr_world_free(&world);
}
