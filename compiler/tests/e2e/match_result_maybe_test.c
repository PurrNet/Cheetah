#include "game.h"
#include "purr_test.h"

#include <string.h>

static bool result_is(const purr_world *w, const char *expected)
{
    uint8_t out[256];
    const uint32_t size = purr_game_api.match_result(w, out, sizeof out);
    return size == strlen(expected) && memcmp(out, expected, size) == 0;
}

PURR_TEST(match_result_is_null_until_the_match_has_one)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    PURR_CHECK(result_is(&w, "null"));
    purr_world_player_joined(&w, purr_player_from_index(1));
    purr_world_tick(&w);
    PURR_CHECK(result_is(&w, "{\"winner\":[\"$player\",2],\"score\":3}"));
}
