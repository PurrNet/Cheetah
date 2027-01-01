#include "game.h"
#include "purr_test.h"

// The game's C has nothing that no code calls (-Werror), and what's confirmed is still told of
PURR_TEST(predict_heard_late)
{
    static purr_world p, q;
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    purr_world_init(&q, 1.0f / 30.0f);
    purr_world_tick(&q);
    const purr_player_id me = purr_player_from_index(0);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, me, NULL);
    purr_world_tick(&p);
    for (int i = 0; i < 3; i++) purr_frame(&p, &q, 1.0f, &q, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.shown == 1);
    purr_local_free(&local);
    purr_world_free(&p);
    purr_world_free(&q);
}
