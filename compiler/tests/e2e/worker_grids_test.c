#include <stdlib.h>

#include "game.h"
#include "purr/worker.h"
#include "purr/time.h"
#ifdef PURR_WORKER_THREADS
#include "purr/platform.h"
#endif
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world;
static purr_local local;
static purr_views views;
static purr_background *pending;
static int32_t visit_width;
static uint32_t visits, visit_bad;

void BeginVisit(const int32_t width)
{
    visit_width = width;
    __atomic_store_n(&visits, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&visit_bad, 0u, __ATOMIC_RELAXED);
}

void OrderedVisit(const purr_int2 at)
{
    const uint32_t i = __atomic_fetch_add(&visits, 1u, __ATOMIC_RELAXED);
    if (at.x != (int32_t)i % visit_width || at.y != (int32_t)i / visit_width)
        __atomic_store_n(&visit_bad, 1u, __ATOMIC_RELAXED);
}

static void defer(void *self, purr_background *job)
{
    (void)self;
    job->next = pending;
    pending = job;
}

static bool help(void *self, const bool helpers_only)
{
    (void)self;
    if (!pending || helpers_only) return false;
    purr_background *job = pending;
    pending = job->next;
    job->work(job->context);
    __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
    return true;
}

static const purr_jobs deferred = {.threads = 1, .background = defer, .help = help};

static void init(const purr_jobs *jobs)
{
    PURR_CHECK(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    views.jobs = jobs;
}

static void frame(void) { purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views); }

static void finish(void)
{
    const uint64_t hash = purr_world_hash(&world);
    const uint64_t until = purr_time_now_ns() + 10000000000ull;
    while (!local.Terrain.done && purr_time_now_ns() < until) {
        while (help(NULL, false)) { }
        frame();
        purr_yield();
    }
    PURR_CHECK(local.Terrain.done);
    purr_text_use(&world.heap, &local.heap);
    static const int32_t expected[] = {9, 14, 18, 0, 10, 67, 2130, 36, 3004, 0, 52};
    PURR_CHECK(purr_list_count(local.Terrain.result) == 11);
    for (int i = 0; i < 11; i++) PURR_CHECK(*(const int32_t *)purr_list_at(local.Terrain.result, i, sizeof(int32_t)) == expected[i]);
    PURR_CHECK(local.Terrain.pixels == 42);
    PURR_CHECK(__atomic_load_n(&visits, __ATOMIC_RELAXED) == (uint32_t)local.Terrain.visits);
    PURR_CHECK(__atomic_load_n(&visit_bad, __ATOMIC_RELAXED) == 0);
    PURR_CHECK(local.Terrain.ordered == local.Terrain.orderedExpected);
    PURR_CHECK(local.Terrain.named == local.Terrain.namedExpected);
    PURR_CHECK(local.Terrain.saved == local.Terrain.savedExpected);
    PURR_CHECK(purr_world_hash(&world) == hash);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(worker_grid_inputs_are_independent_of_later_source_changes)
{
    init(&deferred);
    frame();
    PURR_CHECK(pending && !local.Terrain.done);
    local.Terrain.mutate = true;
    frame();
    world.MatchGrid.change = true;
    purr_world_tick(&world);
    purr_scratch_free();
    finish();
}

PURR_TEST(worker_grid_inputs_restart_after_local_state_restoration)
{
    init(&deferred);
    frame();
    PURR_CHECK(pending && !local.Terrain.done);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
    PURR_CHECK(purr_local_unpack(&local, bytes, size));
    free(bytes);
    PURR_CHECK(pending == NULL);
    finish();
}

PURR_TEST(worker_grid_inputs_work_on_the_fallback_and_platform_pool)
{
    init(NULL);
    const uint64_t hash = purr_world_hash(&world);
    frame();
    PURR_CHECK(purr_world_hash(&world) == hash);
    finish();
#ifdef PURR_WORKER_THREADS
    init(purr_platform_jobs());
    frame();
    PURR_CHECK(purr_world_hash(&world) == hash);
    finish();
#endif
}

PURR_TEST(worker_grid_asset_capture_survives_pack_replacement)
{
    init(&deferred);
    frame();
    PURR_CHECK(help(NULL, false));
    frame(); // The pixel worker has captured the old pack's grid.
    PURR_CHECK(pending && !local.Terrain.done);
    PURR_CHECK(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_scratch_free();
    finish();
}

PURR_TEST(worker_grid_argument_survives_an_await_and_local_state_restoration)
{
    init(&deferred);
    for (int i = 0; i < 20 && !local.Terrain.waiting; i++) {
        while (help(NULL, false)) { }
        frame();
    }
    PURR_CHECK(local.Terrain.waiting && !local.Terrain.done);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
    PURR_CHECK(purr_local_unpack(&local, bytes, size));
    free(bytes);
    purr_scratch_free();
    finish();
}

PURR_TEST(worker_grid_snapshots_progress_with_one_slot_and_oversized_transfers)
{
    init(&deferred);
    const purr_worker_limits limits = {.pending = 1, .transfer_bytes = 1};
    views.worker_limits = &limits;
    finish();
    views.worker_limits = NULL;
}
