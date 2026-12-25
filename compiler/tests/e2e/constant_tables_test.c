#include "game.h"
#include "purr_test.h"
#include "purr/time.h"
#include "purr/worker.h"

#include <string.h>

static purr_world world;
static purr_local local;
static purr_views views;

// The mesh the view hands over to be shown: how often, and whether C got the constants' lists as they're written.
static uint32_t meshes;
static bool mesh_is_the_fan;

void ShowMesh(const Vertex3 *corners, const int32_t corner_count, const int32_t *faces, const int32_t face_count, const purr_float3 at)
{
    meshes++;
    mesh_is_the_fan = corner_count == 3 && face_count == 3 && corners[1].position.x == 1.0f && corners[2].position.y == 1.0f
        && corners[2].color.r == 1.0f && corners[2].color.g == 0.0f && faces[0] == 0 && faces[1] == 1 && faces[2] == 2
        && at.x == 1.0f; // FAN[2].position.y
}

static const Tables *ticked(const int ticks)
{
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < ticks; i++) purr_world_tick(&world);
    return &world.Tables;
}

PURR_TEST(constant_arrays_and_lists_read_by_index)
{
    const Tables *t = ticked(2); // tick 1: i = 1
    PURR_CHECK(t->size == 2.0f);
    PURR_CHECK(t->corner == 0); // QUAD[3]
    PURR_CHECK(t->quadSum == 8);
    PURR_CHECK(t->stepped.x == 0 && t->stepped.y == 0);
    PURR_CHECK(t->cornerSum.x == 2.0f && t->cornerSum.y == 1.0f && t->cornerSum.z == 0.0f);
    PURR_CHECK(t->counts == 64);
}

PURR_TEST(constant_tables_of_structs_enums_and_arrays)
{
    const Tables *t = ticked(1);
    PURR_CHECK(t->spawnSum == -1.0f); // -3 + 2
    PURR_CHECK(t->spawnCount == 6);   // 1 + 3 + Cedar's 2
    PURR_CHECK(t->moreCount == 7);    // 1 + 5 + Birch's 1 + Ash's 0
    PURR_CHECK(t->kinds == 210);      // Birch 1, Ash 0, two of them
    PURR_CHECK(t->order == 201);      // Cedar, Ash, Birch
    PURR_CHECK(t->perKind == 9.0f);   // Cedar: 2 * SIZES[3], Ash: 0.5 * SIZES[1]
    PURR_CHECK(t->grid == 262);       // 6 * 10 + 2 + 200
    PURR_CHECK(t->masks == 254129);   // 128 + 1 + 4000, PRIMES[2] and TRIANGLE[2] through aliases
}

PURR_TEST(constant_tables_are_zero_past_either_end)
{
    const Tables *t = ticked(4); // i = 3
    PURR_CHECK(t->outside == 0);
    PURR_CHECK(t->none == 0);
}

PURR_TEST(constant_tables_work_out_constants_and_cases)
{
    const Tables *t = ticked(4); // i = 3: QUAD[5]'s case
    PURR_CHECK(t->fromConstants == 2 + 30 + 400 + 2000 + 60000);
    PURR_CHECK(t->cased == 3);
    PURR_CHECK(t->firstSize == 5);
    PURR_CHECK(sizeof(t->sized.at) / sizeof(t->sized.at[0]) == 6);
    PURR_CHECK(sizeof(t->tiered.at) / sizeof(t->tiered.at[0]) == 5); // Tier.Values()[1], declared after the singleton
    PURR_CHECK(sizeof(t->six.at) / sizeof(t->six.at[0]) == 6);       // GRID[1][2]
    PURR_CHECK(sizeof(t->two.at) / sizeof(t->two.at[0]) == 2);       // A default's element is zero
    PURR_CHECK(t->tierCase == 0);
    t = ticked(2);
    PURR_CHECK(t->cased == 1);
    PURR_CHECK(t->tierCase == 15); // case int(TIERS[1]) and case TIERS[2]
    PURR_CHECK(t->zeros == 0);
    PURR_CHECK(t->rewind == 0.5f); // maxRewind = REWINDS[1], through a constant
}

// A list constant of as many values as an array holds, its elements' lengths together: 4096
PURR_TEST(list_constants_as_long_as_an_array_read_by_index)
{
    const Tables *t = ticked(2); // i = 1
    PURR_CHECK(t->cubes == 8 + 0 + 800 + 8000);
    PURR_CHECK(t->cubesLoop == 56); // DOWN[0] of the seven CUBEs, none of the default
    PURR_CHECK(t->cubesEach == 7);  // UP[0] of each
}

PURR_TEST(list_constants_are_lists_where_a_list_goes)
{
    const Tables *t = ticked(1);
    PURR_CHECK(t->found);
    PURR_CHECK(t->index == 15);         // QUAD.IndexOf(3) is 5, CORNERS.IndexOf is 1
    PURR_CHECK(t->same == 9);           // SAME_QUAD[5] + its count
    PURR_CHECK(t->helper == 808.0f);    // Through a function taking a List<int>
    PURR_CHECK(t->kept.count == 3 && t->kept.kind == Kind_Cedar && t->kept.at.x == -3.0f);
}

PURR_TEST(a_list_constant_copied_into_the_world_is_its_own)
{
    const Tables *t = ticked(2); // Copied again each tick, then added to: never the constant's
    PURR_CHECK(t->copiedCount == 67); // Seven in the world's copy, six in the constant
    PURR_CHECK(t->copiedLast == 9);   // The copy's seventh; the constant has none
    PURR_CHECK(t->quadSum == 8);
}

PURR_TEST(views_and_workers_read_constant_tables)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    purr_world_tick(&world);
    meshes = 0;
    views.jobs = NULL; // The worker runs as the frame waits for it
    const purr_worker_limits limits = {.pending = 1, .transfer_bytes = 1};
    views.worker_limits = &limits;
    const uint64_t until = purr_time_now_ns() + 10000000000ull;
    while (!local.Display.done && purr_time_now_ns() < until) {
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
        purr_yield();
    }
    PURR_CHECK(local.Display.done);
    PURR_CHECK(local.Display.size == 2.0f + world.Tables.size); // SIZES[Birch], and what the match read
    PURR_CHECK(local.Display.quad == 9);                        // QUAD[5] + six
    PURR_CHECK(local.Display.worker == 27);
    PURR_CHECK(meshes > 0 && mesh_is_the_fan); // The view handed over the constants' mesh
    purr_local_free(&local);
    purr_world_free(&world);
    views.worker_limits = NULL;
}
