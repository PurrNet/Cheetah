#include "game.h"
#include "purr_test.h"

PURR_TEST(predict_menu)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    PURR_REQUIRE(w.Clock.ticks == 1);
    const purr_player_id me = purr_player_from_index(0);
    PURR_REQUIRE(purr_game_api.predict_far(&w, me, NULL));
    purr_world_tick(&w);
    purr_game_api.predict_born(&w, NULL, me, NULL);
    purr_world_tick(&w);
    PURR_CHECK(w.Clock.ticks == 1);
    purr_world_free(&w);
}
