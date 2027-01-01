#include "game.h"
#include "purr_test.h"

static purr_world p, was, q;

PURR_TEST(predict_gone_rows)
{
    const purr_game *const g = &purr_game_api;
    const purr_player_id me = purr_player_from_index(0);
    purr_world_init(&q, 1.0f / 60.0f);
    g->player_joined(&q, me);
    purr_world_tick(&q);
    purr_world_tick(&q); // (The notes are taken in this one)
    for (int tick = 0; tick < 12; tick++) {
        purr_world_copy(&p, &q);
        purr_player_set near = {0};
        PURR_CHECK(g->predict_far(&p, me, &near));
        purr_world_copy(&was, &p);
        purr_world_tick(&p);
        (void)g->predict_born(&p, &was, me, &near);
        purr_world_tick(&q);
        PURR_CHECK(g->near_same(&p, &q, &near, me));
    }
    purr_world_free(&p);
    purr_world_free(&was);
    purr_world_free(&q);
}
