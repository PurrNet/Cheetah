#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"
#include "purr/time.h"
#include "purr/worker.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

PURR_TEST(long_list_constants_are_read_as_written)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    static purr_world world;
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    const Read *r = &world.Read;
    PURR_CHECK(r->count == 5000 && r->points == 1600);
    PURR_CHECK(r->at == -241 && r->last == 279 && r->past == 0);
    PURR_CHECK(r->sum == -1950);
    PURR_CHECK(r->x == 750.0f - 2.5f);
    PURR_CHECK(r->held == -500 && r->written == -500 + 4);
    purr_local local = {0};
    purr_views views = {.jobs = NULL}; // The worker runs as the frame waits for it
    const purr_worker_limits limits = {.pending = 1, .transfer_bytes = 1};
    views.worker_limits = &limits;
    purr_local_init(&local);
    const uint64_t until = purr_time_now_ns() + 10000000000ull;
    while (!local.Seen_local.worked && purr_time_now_ns() < until) {
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        purr_yield();
    }
    PURR_CHECK(local.Seen_local.worked == 4611);
    PURR_CHECK(local.Seen_local.count == 5000 && local.Seen_local.sum == -1950);
    purr_local_free(&local);
    purr_world_free(&world);
}
