#include "game.h"
#include "purr_test.h"
#include <stdlib.h>
#ifdef PURR_TASK_MIGRATION
#include "purr/migrate.h"
extern const purr_layout purr_game_layout;
#endif

static purr_world world;
static purr_local local;
static purr_views views;

static void frame(void)
{
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
}

static void init(void)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
}

static void finish(void)
{
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(task_match_handles_preserve_results_and_cancellation_in_snapshots)
{
    init();
    purr_world_tick(&world);
    static purr_world snapshot;
    purr_world_copy(&snapshot, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    static purr_world packed;
    PURR_REQUIRE(purr_world_unpack(&packed, bytes, size));
    free(bytes);
    for (int i = 0; i < 8; i++) {
        purr_world_tick(&world);
        purr_world_tick(&snapshot);
        purr_world_tick(&packed);
    }
    PURR_CHECK(world.MatchResults.answer == 11 && !world.MatchResults.failed);
    PURR_CHECK(world.MatchResults.polymorphic == 13);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&snapshot));
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&packed));
    purr_world_free(&snapshot);
    purr_world_free(&packed);
    finish();
}

PURR_TEST(task_local_handles_and_cached_results_survive_packing)
{
    init();
    for (int stage = 0; stage < 8; stage++) {
        frame();
        const uint32_t size = purr_local_pack(&local, NULL, 0);
        void *bytes = malloc(size);
        PURR_REQUIRE(bytes);
        PURR_REQUIRE(purr_local_pack(&local, bytes, size) == size);
        PURR_REQUIRE(purr_local_unpack(&local, bytes, size));
        free(bytes);
    }
    PURR_CHECK(local.Results.valuesRight);
    PURR_CHECK(local.Results.first == 42 && local.Results.second == 42);
    PURR_CHECK(local.Results.workerValue == 34);
    finish();
}

PURR_TEST(task_handles_share_one_operation_and_repeated_results)
{
    init();
    for (int i = 0; i < 8; i++) frame();
    PURR_CHECK(local.Results.first == 42 && local.Results.second == 42);
    PURR_CHECK(local.Results.calls == 1);
    PURR_CHECK(local.Results.workerValue == 34);
    PURR_CHECK(local.Results.valuesRight);
    PURR_CHECK(local.Results.order == 12);
    PURR_CHECK(local.Results.inferred == 13 && local.Results.polymorphic == 26);
    PURR_CHECK(local.Results.engineWaitsRight);
    PURR_CHECK(local.Results.afterCancel == 111 && local.Results.independent == 1);
    PURR_CHECK(local.Results.attached == 18);
    finish();
}

PURR_TEST(task_completed_results_are_reclaimed_when_handles_leave_state)
{
    init();
    uint32_t baseline = 0;
    for (int burst = 0; burst < 128; burst++) {
        local.Results.started = false;
        for (int i = 0; i < 8; i++) frame();
        PURR_CHECK(local.Results.valuesRight);
        local.Results.build = (purr_task_handle0){0};
        local.Results.worker = (purr_task_handle0){0};
        local.Results.firstWaiter = (purr_task_handle1){0};
        local.Results.secondWaiter = (purr_task_handle1){0};
        frame();
        PURR_CHECK(local.purr_tasks_function_purr_completed_function_Calculate.count == 0);
        PURR_CHECK(local.purr_tasks_function_purr_completed_function_Read.count == 0);
        PURR_CHECK(local.purr_tasks_function_purr_completed_function_Numbers.count == 0);
        PURR_CHECK(purr_list_count(local.purr_local_task_slots.slots) <= 32);
        if (burst == 1) baseline = purr_heaps_used(&local.heap);
        if (burst > 1) PURR_CHECK(purr_heaps_used(&local.heap) == baseline);
    }
    finish();
}

PURR_TEST(task_cancelling_one_waiter_preserves_the_other)
{
    init();
    frame();
    local.Results.cancelFirst = true;
    for (int i = 0; i < 8; i++) frame();
    PURR_CHECK(local.Results.first == 0 && local.Results.second == 42);
    PURR_CHECK(local.Results.calls == 1);
    finish();
}

PURR_TEST(task_stale_handles_do_not_alias_reused_storage)
{
    init();
    for (int i = 0; i < 8; i++) frame();
    const purr_task_handle_value stale = local.Results.build;
    local.Results.build = (purr_task_handle_value){0};
    local.Results.firstWaiter = (purr_task_handle_value){0};
    local.Results.secondWaiter = (purr_task_handle_value){0};
    frame();
    local.Results.started = false;
    local.Results.first = local.Results.second = 0;
    frame();
    const purr_task_handle_value fresh = local.Results.build;
    PURR_CHECK(!purr_task_handle_equal(stale, fresh));
    local.Results.build = stale;
    local.Results.cancelBuild = true;
    local.Results.readStored = true;
    for (int i = 0; i < 8; i++) frame();
    PURR_CHECK(local.Results.first == 42 && local.Results.second == 42);
    PURR_CHECK(local.Results.stored == 0);
    finish();
}

PURR_TEST(task_unreachable_result_cycles_are_reclaimed)
{
    init();
    for (int i = 0; i < 8; i++) frame();
    PURR_CHECK(local.purr_tasks_function_purr_completed_function_MakeLink.count == 2);
    local.Links.clear = true;
    frame();
    PURR_CHECK(local.purr_tasks_function_purr_completed_function_MakeLink.count == 0);
    finish();
}

#ifdef PURR_TASK_MIGRATION
static void migrate_local(const bool drop_tasks)
{
    const purr_layout *layout = &purr_game_layout;
    purr_layout changed = *layout;
    purr_layout_tasks *tasks = malloc(layout->local.task_count * sizeof *tasks);
    PURR_REQUIRE(tasks);
    for (uint32_t i = 0; i < layout->local.task_count; i++) {
        tasks[i] = layout->local.tasks[i];
        if (drop_tasks) tasks[i].name = "incompatible task code or result schema";
    }
    changed.local.tasks = tasks;
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    void *bytes = malloc(size), *carried = NULL;
    uint32_t carried_size = 0;
    purr_migration migration = {0};
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_local_pack(&local, bytes, size) == size);
    PURR_REQUIRE(purr_migrate_world(&changed, &changed.local, bytes, size,
                                   layout, &layout->local, &carried, &carried_size, &migration));
    PURR_REQUIRE(purr_local_unpack(&local, carried, carried_size));
    PURR_CHECK(drop_tasks ? migration.tasks_dropped > 0 : migration.tasks_dropped == 0);
    free(carried); free(bytes); free(tasks);
}

PURR_TEST(task_reload_preserves_running_and_completed_handles)
{
    init();
    frame();
    const purr_task_handle_value running = local.Results.build;
    migrate_local(false);
    PURR_CHECK(purr_task_handle_equal(running, local.Results.build));
    for (int i = 0; i < 8; i++) frame();
    migrate_local(false);
    local.Results.readStored = true;
    frame();
    PURR_CHECK(local.Results.first == 42 && local.Results.second == 42);
    PURR_CHECK(local.Results.stored == 42);
    finish();
}

PURR_TEST(task_reload_dropped_operations_leave_harmless_stale_handles)
{
    init();
    for (int i = 0; i < 8; i++) frame();
    const purr_task_handle_value completed = local.Results.build;
    migrate_local(true);
    PURR_CHECK(purr_task_handle_equal(completed, local.Results.build));
    local.Results.readStored = true;
    local.Results.cancelBuild = true;
    frame();
    PURR_CHECK(local.Results.stored == 0);
    finish();
}
#endif

PURR_TEST(task_cancelling_the_operation_ends_all_waiters)
{
    init();
    frame();
    local.Results.cancelBuild = true;
    for (int i = 0; i < 8; i++) frame();
    PURR_CHECK(local.Results.first == 0 && local.Results.second == 0);
    PURR_CHECK(local.Results.calls == 1);
    finish();
}
