#include <stdio.h>
#include "game.h"
#include "purr_test.h"

#include <string.h>

// The result as the game table gives it: its size asked for first, then its bytes
static bool result_is(const purr_world *w, const char *expected)
{
    static uint8_t out[4096];
    const uint32_t size = purr_game_api.match_result(w, NULL, 0);
    PURR_CHECK(size == strlen(expected));
    if (size > sizeof out) return false;
    memset(out, 0xEE, sizeof out);
    PURR_CHECK(purr_game_api.match_result(w, out, size - 1u) == size && out[0] == 0xEE); // No room: nothing written
    PURR_CHECK(purr_game_api.match_result(w, out, size) == size && out[size] == 0xEE);
    if (memcmp(out, expected, size) == 0) return true;
    printf("    %.*s\n", (int)size, (const char *)out);
    return false;
}

PURR_TEST(match_result_is_the_marked_struct_and_changes_nothing)
{
    static purr_world w, before;
    purr_world_init(&w, 1.0f / 60.0f);
    PURR_CHECK(result_is(&w, "{\"winner\":null,\"nobody\":null,\"placed\":[],\"laps\":[\"$players\",{}],\"left\":[],\"said\":{},"
                             "\"words\":[],\"at\":[0,0,0]}"));
    purr_world_player_joined(&w, purr_player_from_index(1));
    purr_world_player_joined(&w, purr_player_from_index(3));
    purr_world_tick(&w);
    purr_world_player_left(&w, purr_player_from_index(3));
    purr_world_tick(&w);
    purr_world_copy(&before, &w);
    purr_world_tick(&w);
    PURR_CHECK(purr_world_ended(&w));
    const uint64_t hash = purr_world_hash(&w);
    // A player is an array of a text and a number, which nothing a player says can be: `words` and `said` hold the same
    // text, and stay what they are
    static const char final[] =
        "{\"winner\":[\"$player\",4],\"nobody\":null,\"placed\":["
        "{\"player\":[\"$player\",2],\"score\":10,\"seconds\":1.5,\"medal\":\"Silver\",\"name\":\"Ann \\\"2\\\"\"},"
        "{\"player\":[\"$player\",4],\"score\":10,\"seconds\":1.5,\"medal\":\"Silver\",\"name\":\"Ann \\\"2\\\"\"}],"
        "\"laps\":[\"$players\",{\"2\":6,\"4\":6}],\"left\":[[\"$player\",4]],\"said\":{\"$player\":9},\"words\":[\"$player\"],\"at\":[1,2,3]}";
    PURR_CHECK(result_is(&w, final));
    PURR_CHECK(purr_world_hash(&w) == hash && purr_scratch_mark() == 0);
    // Back a tick, as a wrong guess is, it is that tick's; the other world's is its own whichever was read last
    PURR_CHECK(result_is(&before, "{\"winner\":null,\"nobody\":null,\"placed\":[],\"laps\":[\"$players\",{\"2\":4,\"4\":4}],"
                                  "\"left\":[[\"$player\",4]],\"said\":{},\"words\":[],\"at\":[0,0,0]}"));
    PURR_CHECK(result_is(&w, final));
    purr_world_free(&before);
    purr_world_free(&w);
}
