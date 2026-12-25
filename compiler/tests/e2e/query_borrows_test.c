#include "game.h"
#include "purr_test.h"

PURR_TEST(query_borrows_project_rows_preserve_filters_and_forward_capabilities)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const Checks *c = &world.Checks;
    PURR_CHECK(c->total == 50 && c->projected == 100 && c->filtered == 50 && c->method == 150);
    PURR_CHECK(c->pairs == 504 && c->swapped == 405 && c->named == 504 && c->empty == 0);
    PURR_CHECK(c->actions == 2);
    PURR_CHECK(c->sorted == 10);
    PURR_CHECK(world.ProbeGrid.total == 200);
    PURR_CHECK(world.ActionChecks.total == 30);
    PURR_CHECK(c->before == 50 && c->after == 47 && c->calls == 0 && !c->skipped);
    PURR_CHECK(purr_get_Value(&world, c->first).number == 8);
    PURR_CHECK(c->tasks == 0);
    purr_world_tick(&world);
    PURR_CHECK(c->tasks == 1);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
}

PURR_TEST(query_borrows_replay_without_changing_retained_worlds)
{
    purr_world world = {0}, snapshot = {0}, replay = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    purr_world_tick(&world);
    PURR_CHECK(world.ActionChecks.total == 30);
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    PURR_CHECK(purr_get_Value(&snapshot, snapshot.Checks.first).number == 10);
    purr_world_copy(&replay, &snapshot);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&replay));
    purr_world_tick(&world);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&replay));
    purr_world_free(&replay);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
