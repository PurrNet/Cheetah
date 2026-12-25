#include "game.h"
#include "purr_test.h"
#include "purr/time.h"
#include "purr/worker.h"
#ifdef PURR_WORKER_THREADS
#include "purr/platform.h"
#endif

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world;
static purr_local local;
static purr_views views;

PURR_TEST(workers_keep_nested_values_arrays_optionals_and_errors)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    for (int pass = 0; pass < 2; pass++) {
        purr_world_init(&world, 1.0f);
        purr_local_init(&local);
        views.jobs = NULL;
        const purr_worker_limits limits = {.pending = 1, .transfer_bytes = 1};
        views.worker_limits = &limits;
#ifdef PURR_WORKER_THREADS
        if (pass) views.jobs = purr_platform_jobs();
#else
        (void)pass;
#endif
        const uint64_t until = purr_time_now_ns() + 10000000000ull;
        while (!local.Results.done && purr_time_now_ns() < until) {
            purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
            purr_yield();
        }
        PURR_CHECK(local.Results.done);
        PURR_CHECK(local.Results.good);
        purr_local_free(&local);
        purr_world_free(&world);
        views.worker_limits = NULL;
    }
}
