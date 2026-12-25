#include "game.h"
#include "purr_test.h"

#include <string.h>

PURR_TEST(match_result_of_several_fields_has_each_by_its_name)
{
    static purr_world w;
    uint8_t out[256];
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_player_joined(&w, purr_player_from_index(0));
    purr_world_tick(&w);
    static const char expected[] = "{\"winner\":[\"$player\",1],\"scores\":[\"$players\",{\"1\":7}],\"best\":1,\"none\":null}";
    const uint32_t size = purr_game_api.match_result(&w, out, sizeof out);
    PURR_CHECK(size == sizeof expected - 1u && memcmp(out, expected, size) == 0);
    purr_world_free(&w);
}
