#include "game.h"
#include "purr_test.h"
#include "purr/pack.h"
#include "purr/preparation.h"
#ifdef PURR_WORKER_THREADS
#include "purr/platform.h"
#include "purr/time.h"
#endif

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

PURR_TEST(scene_preparation_parallel_helpers_read_packed_constants)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world one = {0}, many = {0};
    purr_world_init(&one, 0.1f);
    purr_game_api.start(&many, 0.1f, NULL, 0);
    const purr_jobs *jobs = NULL;
#ifdef PURR_WORKER_THREADS
    jobs = purr_platform_jobs();
#endif
    purr_preparation *state = NULL;
    while (!purr_preparation_update(&state, &purr_game_api, &many, jobs, NULL)) {
#ifdef PURR_WORKER_THREADS
        purr_yield();
#endif
    }
    PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
    PURR_CHECK(purr_list_count(many.State.values) == 8192);
    for (int32_t i = 0; i < 8192; i++) {
        const int32_t coefficients[] = {17, 23, 31};
        int32_t expected = 0;
        for (int32_t j = 0; j < 64; j++) expected += coefficients[(i + j) % 3];
        const int32_t *value = purr_list_read(&many.heap, many.State.values, i, sizeof *value);
        PURR_CHECK(value && *value == expected);
    }
    purr_world_free(&one);
    purr_world_free(&many);
}
