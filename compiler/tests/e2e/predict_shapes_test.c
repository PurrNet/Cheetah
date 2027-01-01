#include "game.h"
#include "purr_test.h"

static purr_world p, q;
static purr_local local;
static purr_views views;

// What a view adds up of a tree grown by `step`: its name's length, and three worths
static int32_t sum(const int32_t step) { return 6 * 1000000 + step * 111; }

PURR_TEST(predict_shapes_a_far_tree_is_drawn_as_confirmed)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    purr_local_init(&local);
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_tick(&q);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, me, &near);
    p.inputs[0].step = q.inputs[0].step = 3;
    q.inputs[1].step = 9;
    purr_world_tick(&p);
    purr_world_tick(&q);
#if defined PLACELESS && !defined OWNED
    const bool far = false; // Without a position nothing is, so the other player's tree counts, and is drawn as predicted
#else
    const bool far = true;
#endif
    PURR_CHECK(purr_game_api.near_same(&p, &q, &near, me) == far);
    purr_frame(&p, NULL, 1, &q, NULL, 1, &local, &views);
    PURR_CHECK(local.Drawn.near == sum(3));
    PURR_CHECK(local.Drawn.far == (far ? sum(9) : 0));
    purr_local_free(&local);
    purr_world_free(&p);
    purr_world_free(&q);
}
