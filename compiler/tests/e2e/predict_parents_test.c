#include "game.h"
#include "purr_test.h"

// The predicted ticks after one that left something near under another parent don't stand
PURR_TEST(predict_parents)
{
    static purr_world p, q;
    purr_world_init(&q, 1.0f / 60.0f);
    const purr_player_id me = purr_player_from_index(0);
    purr_game_api.player_joined(&q, me);
    purr_world_tick(&q);
    for (int tick = 0; tick < 3; tick++) {
        purr_player_set near = {0};
        purr_world_copy(&p, &q);
        PURR_CHECK(purr_game_api.predict_far(&p, me, &near));
        purr_world_tick(&p);
        purr_world_tick(&q);
        PURR_CHECK(p.purr_hierarchy.nodes.live == (tick < 2 ? 0 : 2)); // The one below and the one above
        PURR_CHECK(q.purr_hierarchy.nodes.live == (tick < 1 ? 0 : 2));
        PURR_CHECK(purr_game_api.near_same(&p, &q, &near, me) == (tick != 1));
    }
    purr_world_free(&p);
    purr_world_free(&q);
}
