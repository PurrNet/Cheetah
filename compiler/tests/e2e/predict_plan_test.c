#include "game.h"
#include "purr_test.h"

PURR_TEST(prediction_plan)
{
    static purr_world p, q;
    static purr_local local;
    static purr_views views;
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    purr_local_init(&local);
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_tick(&q);
    purr_world_copy(&p, &q);
    const int count = q.Census.count;
    const purr_entity mine = purr_entity_in_slot(&q.entities, 2), other = purr_entity_in_slot(&q.entities, 1);
    const int ran = purr_get_Unit(&q, other).runs;
    PURR_REQUIRE(purr_game_api.predict_far(&p, me, &near));
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&p);
        purr_game_api.predict_born(&p, NULL, me, &near);
        purr_world_tick(&q);
        PURR_CHECK(p.Census.count == count && q.Census.count > count);
        PURR_CHECK(purr_get_Unit(&p, other).runs == ran);
        PURR_CHECK(purr_get_Unit(&p, mine).runs == purr_get_Unit(&q, mine).runs);
        PURR_CHECK(p.Wind.value == q.Wind.value && p.Wind.value > 10);
        PURR_CHECK(purr_get_Unit(&p, mine).value == purr_get_Unit(&q, mine).value);
        PURR_CHECK(p.Mixed.counted == q.Mixed.counted);
    }
    PURR_CHECK(purr_get_Unit(&q, mine).watching == 0 && purr_get_Unit(&p, mine).watching == 0);
    q.Mixed.driven = p.Mixed.driven;
    PURR_CHECK(purr_game_api.near_same(&p, &q, &near, me));
    q.Mixed.counted++;
    PURR_CHECK(!purr_game_api.near_same(&p, &q, &near, me));
    q.Mixed.driven++;
    purr_frame(&p, NULL, 1, &q, NULL, 1, &local, &views);
    PURR_CHECK(local.Drawn.count == q.Census.count);
    PURR_CHECK(local.Drawn.driven == p.Mixed.driven && local.Drawn.counted == p.Mixed.counted);
    // A due task stays runnable while its owner is outside the set.
    Unit body = purr_get_Unit(&p, other);
    body.at.x = 1;
    purr_set_Unit(&p, other, body);
    purr_set_Owner(&p, other, (Owner){.player = me});
    purr_game_api.predict_far(&p, me, &near);
    purr_world_tick(&p);
    PURR_CHECK(purr_get_Unit(&p, other).runs == ran + 1);
    purr_local_free(&local);
    purr_world_free(&p);
    purr_world_free(&q);
}
