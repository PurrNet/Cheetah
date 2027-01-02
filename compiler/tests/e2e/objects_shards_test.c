#include "game.h"
#include "purr_test.h"

static purr_world was[2], now[2];
static purr_local local;
static purr_views views;

PURR_TEST(objects_of_each_shard_a_frame_draws)
{
    purr_local_init(&local);
    for (int i = 0; i < 2; i++) {
        purr_world_init(&now[i], 1.0f / 30.0f);
        now[i].purr_identity_clock = 1u + 100u * (uint64_t)i; // So each one's Spot is another, and not one that both own
        for (int tick = i ? 5 : 2; tick > 0; tick--) {
            if (tick == 1) purr_world_copy(&was[i], &now[i]);
            purr_world_tick(&now[i]);
        }
    }
    // This one's object goes from 4 to 8, the other's from 16 to 20
    const purr_view_worlds other = {.current = &now[1], .previous = &was[1], .alpha = 0.5f,
                                    .verified = &now[1], .verified_previous = &was[1], .verified_alpha = 0.75f};
    purr_frame_shards(&other, 1u);
    purr_frame(&now[0], &was[0], 0.25f, &now[0], &was[0], 0.5f, &local, &views);
    const Seen *seen = &local.Seen;
    PURR_CHECK(seen->spots == 2 && seen->steps == 7);
    PURR_CHECK(seen->lead == 5.0f + 18.0f && seen->sure == 6.0f + 19.0f);
    PURR_CHECK(seen->list == 8.0f + 20.0f);
    purr_local_free(&local);
    for (int i = 0; i < 2; i++) {
        purr_world_free(&was[i]);
        purr_world_free(&now[i]);
    }
}
