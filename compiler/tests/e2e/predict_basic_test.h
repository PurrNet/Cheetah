#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(predict_resets_action_and_keeps_movement)
{
    purr_world_init(&world, 1.0f / 60.0f);
    const Controls input = {.jump = true, .selection = 9, .move = 2.0f};
    purr_world_set_server_input(&world, input);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.jumps == 1 && world.Seen.position == 2.0f);
    const purr_player_set keep = {0};
    PURR_REQUIRE(purr_game_api.predict_inputs != NULL);
    PURR_CHECK(purr_game_api.predict_inputs(&world, &keep));
    PURR_CHECK(!world.inputs[PURR_SERVER_INPUT].jump && world.inputs[PURR_SERVER_INPUT].selection == 3);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.jumps == 1 && world.Seen.releases == 0 && world.Seen.position == 4.0f);
    PURR_CHECK(!purr_game_api.predict_inputs(&world, &keep));
    purr_world_free(&world);
}
