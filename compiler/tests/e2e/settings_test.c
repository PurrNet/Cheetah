#include <string.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(settings_are_in_the_game)
{
    PURR_CHECK(purr_game_api.tick_rate == 30);
    PURR_REQUIRE(purr_game_api.title);
    PURR_CHECK(strcmp(purr_game_api.title, "Purr \"settings\"") == 0);
    PURR_CHECK(purr_game_api.stats); // Set through a constant
    PURR_CHECK(purr_game_api.debug_views && !purr_game_api.host_migration); // Set, and left at its default
}

// Each block sets what the others don't, wherever it's written: the file's
// second one, and another file's.
PURR_TEST(settings_of_every_block_are_the_games)
{
    PURR_CHECK(purr_game_api.tick_rate == 30 && purr_game_api.stats);
    PURR_CHECK(purr_game_api.debug_views && purr_game_api.ticks_alongside);
    PURR_CHECK(purr_game_api.max_players == 4 && PURR_GAME_PLAYERS == 4);
    PURR_CHECK(purr_game_api.timeout == 12u);
    PURR_CHECK(purr_game_api.late_join == 60);
}

// A session whose desc leaves the tick rate out runs its matches at the game's.
PURR_TEST(settings_tick_rate_runs_the_match)
{
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api});
    double t = 0.0;
    purr_session_start(s, NULL, t);
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
    }
    const purr_world *w = purr_session_server_world(s);
    PURR_REQUIRE(w);
    PURR_CHECK(w->Time.dt == 1.0f / 30.0f && w->Time.tickRate == 30);
    PURR_CHECK(w->Time.t == (float)w->Time.tick * w->Time.dt);
    PURR_CHECK(w->Time.tick >= 28 && w->Time.tick <= 31); // A second at 30 ticks a second
    purr_session_destroy(s);

    // The desc's own rate goes over it.
    s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60});
    t = 0.0;
    purr_session_start(s, NULL, t);
    purr_session_update(s, t + 0.1);
    PURR_CHECK(((const purr_world *)purr_session_server_world(s))->Time.dt == 1.0f / 60.0f);
    PURR_CHECK(((const purr_world *)purr_session_server_world(s))->Time.tickRate == 60);
    purr_session_destroy(s);
}
