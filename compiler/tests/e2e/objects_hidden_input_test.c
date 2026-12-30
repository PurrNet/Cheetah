// What a hidden player sends tells the others nothing, and an input's objects are made as it's filled in and put right
// (objects_hidden_input.purr).
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

enum { PLAYERS = 3, SEES = 1, LAST = 8 };

static purr_player_id player(const int p) { return purr_player_from_index(p); }

PURR_TEST(objects_hidden_input_is_filled_in)
{
    purr_devices d = {0};
    PURR_CHECK(purr_input_sample(&d, NULL).at.hp == 2 && purr_input_sample(&d, NULL).pair.left.power == 2);
    purr_button_set(&d.keyboard.a, true);
    const purr_input in = purr_input_sample(&d, NULL);
    PURR_CHECK(in.at.power == 9 && in.pair.left.power == 9 && in.both.at[1].hp == 4);
}

PURR_TEST(objects_hidden_input_tells_nobody)
{
    static purr_world few, many;
    purr_world_init(&few, 0.05f);
    purr_world_init(&many, 0.05f);
    for (int t = 1; t <= LAST; t++) {
        purr_input in = {0};
        in.at.hp = 60 + t;
        in.pair.right.hp = -3;
        in.both.at[0].hp = 30;
        purr_world_set_input(&few, player(0), in);
        purr_world_set_input(&many, player(0), in);
        PURR_CHECK(few.inputs[0].at.hp == 50 && !few.inputs[0].pair.right.hp && few.inputs[0].both.at[0].hp == 20);
        purr_world_set_input(&few, player(SEES), (purr_input){0});
        in.at.power = t % 4;
        in.at.hp = t * 30 % 70;
        purr_world_set_input(&many, player(SEES), in);
        purr_world_tick(&few);
        purr_world_tick(&many);
        PURR_CHECK(purr_world_hash(&few) != purr_world_hash(&many));
        for (int p = 0; p < PLAYERS; p++) {
            if (p == SEES) continue;
            uint32_t size = 0, size_many = 0;
            uint8_t *bytes = purr_game_api.client_state(&few, player(p), &size), *bytes_many = purr_game_api.client_state(&many, player(p), &size_many);
            PURR_CHECK(size == size_many && memcmp(bytes, bytes_many, size) == 0);
            PURR_CHECK(purr_game_api.client_hash(&few, player(p)) == purr_game_api.client_hash(&many, player(p)));
            free(bytes);
            free(bytes_many);
        }
    }
    purr_world_free(&few);
    purr_world_free(&many);
}
