#include <stdlib.h>

#include "game.h"
#include "purr/text.h"
#include "purr/worker.h"
#include "purr/time.h"
#ifdef PURR_WORKER_THREADS
#include "purr/platform.h"
#endif
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

static purr_background *pending;
static void defer(void *self, purr_background *job)
{
    (void)self;
    job->next = pending;
    pending = job;
}

static void complete(void)
{
    while (pending) {
        purr_background *job = pending;
        pending = job->next;
        job->work(job->context);
        __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
    }
}

static bool deferred_help(void *self, const bool helpers_only)
{
    (void)self;
    if (helpers_only || !pending) return false;
    purr_background *job = pending;
    pending = job->next;
    job->work(job->context);
    __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
    return true;
}

static const purr_jobs deferred = {.threads = 1, .background = defer, .help = deferred_help};

static void init(void)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    purr_text_use(&world.heap, &local.heap);
    for (int32_t i = 0; i < 10000; i++) *(int32_t *)purr_list_add(&local.Meshing.source.voxels, sizeof i, PURR_IN_LOCAL) = i;
    purr_text_set(&local.Meshing.source.name, purr_str_from_cstr("chunk"), PURR_IN_LOCAL);
}

static void check_result(void)
{
    PURR_CHECK(local.Meshing.finished);
    purr_text_use(&world.heap, &local.heap);
    PURR_CHECK(purr_list_count(local.Meshing.result.faces) == 10000);
    for (int32_t i = 0; i < 10000; i++) {
        PURR_CHECK(*(const int32_t *)purr_list_at(local.Meshing.result.faces, i, sizeof(int32_t)) == i * 3 + 1);
    }
    PURR_CHECK(purr_str_eq(purr_text_view(local.Meshing.result.name), purr_str_from_cstr("chunk built")));
}

PURR_TEST(local_workers_owned_result)
{
    init();
    views.jobs = NULL;
    const uint64_t hash = purr_world_hash(&world);
    for (int i = 0; i < 5 && !local.Meshing.finished; i++) {
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    }
    check_result();
    PURR_CHECK(purr_world_hash(&world) == hash);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(local_workers_start_preserves_readonly_match_and_attached_fields)
{
    init();
    views.jobs = &deferred;
    purr_world previous = {0};
    purr_world_copy(&previous, &world);
    const purr_entity entity = purr_entity_in_slot(&world.entities, 1);
    WorkerPreview preview = purr_get_WorkerPreview(&world, entity);
    preview.value = 17;
    purr_set_WorkerPreview(&world, entity, preview);
    const uint64_t hash = purr_world_hash(&world);
    const uint64_t previous_hash = purr_world_hash(&previous);
    purr_frame(&world, &previous, 0.5f, NULL, NULL, 1, &local, &views);
    PURR_CHECK(pending != NULL && !local.Meshing.finished);
    PURR_CHECK(local.Meshing.matchBefore == 12 && local.Meshing.matchAfter == 12);
    PURR_CHECK(purr_get_WorkerPreview_local(&local, entity).result == 42);
    PURR_CHECK(purr_get_WorkerPreview(&world, entity).value == 17);
    PURR_CHECK(purr_world_hash(&world) == hash && purr_world_hash(&previous) == previous_hash);
    complete();
    purr_frame(&world, &previous, 0.5f, NULL, NULL, 1, &local, &views);
    check_result();
    PURR_CHECK(purr_get_WorkerPreview_local(&local, entity).result == 42);
    PURR_CHECK(purr_world_hash(&world) == hash && purr_world_hash(&previous) == previous_hash);
    purr_local_free(&local);
    purr_world_free(&previous);
    purr_world_free(&world);
}

PURR_TEST(local_workers_capture_survives_source_changes)
{
    init();
    views.jobs = &deferred;
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(!local.Meshing.finished);
    PURR_CHECK(pending != NULL);
    purr_text_use(&world.heap, &local.heap);
    purr_list_clear(&local.Meshing.source.voxels, sizeof(int32_t));
    purr_text_set(&local.Meshing.source.name, purr_str_from_cstr("changed"), PURR_IN_LOCAL);
    purr_scratch_free();
    complete();
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    check_result();
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(local_workers_restart_after_serialization)
{
    init();
    views.jobs = &deferred;
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(!local.Meshing.finished && pending);
    // The nested async call keeps its own arguments across restoration.
    purr_text_use(&world.heap, &local.heap);
    purr_list_clear(&local.Meshing.source.voxels, sizeof(int32_t));
    purr_text_set(&local.Meshing.source.name, purr_str_from_cstr("changed"), PURR_IN_LOCAL);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
    PURR_CHECK(((const purr_local *)(const void *)bytes)->purr_workers == NULL);
    PURR_CHECK(((const purr_local *)(const void *)bytes)->purr_worker_jobs == NULL);
    PURR_CHECK(purr_local_unpack(&local, bytes, size));
    free(bytes);
    PURR_CHECK(pending == NULL); // The old provider was drained before disposal.
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(pending != NULL);
    complete();
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    check_result();
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(local_workers_reload_drains_old_code_and_restarts)
{
    init();
    views.jobs = &deferred;
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(pending != NULL);
    purr_text_use(&world.heap, &local.heap);
    purr_list_clear(&local.Meshing.source.voxels, sizeof(int32_t));
    purr_text_set(&local.Meshing.source.name, purr_str_from_cstr("changed"), PURR_IN_LOCAL);
    purr_local_rebind_resources(&local, true);
    PURR_CHECK(pending == NULL);
    PURR_CHECK(local.purr_workers == NULL);
    PURR_CHECK(!local.Meshing.finished);
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(pending != NULL);
    complete();
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    check_result();
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(local_workers_end_with_their_owner)
{
    init();
    views.jobs = &deferred;
    local.Control.spawn = true;
    for (int i = 0; i < 2; i++) purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.purr_tasks_function_FinishOwner.count == 1);
    local.Control.destroy = true;
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.purr_tasks_function_FinishOwner.count == 0);
    complete(); // An abandoned worker has no binding back to the dead entity.
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(purr_local_entity_count(&local) == 0);
    purr_local_free(&local);
    purr_world_free(&world);
}

#ifdef PURR_WORKER_THREADS
PURR_TEST(local_workers_on_platform_pool)
{
    init();
    views.jobs = purr_platform_jobs();
    const uint64_t until = purr_time_now_ns() + 10000000000ull;
    while (!local.Meshing.finished && purr_time_now_ns() < until) {
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
        purr_yield();
    }
    check_result();
    purr_local_free(&local);
    purr_world_free(&world);
}
#endif
