#include "predict_basic_test.h"

PURR_TEST(predict_charge_until_actual_release)
{
    static purr_world guess;
    const purr_player_set keep = {0};
    purr_world_init(&world, 1.0f / 50.0f);
    for (int tick = 0; tick < 20; ++tick) {
        // Each real held sample replaces the last guess and advances the prediction frontier.
        purr_world_set_server_input(&world, (Controls){.jump = true, .hold = true});
        purr_world_tick(&world);
        purr_world_copy(&guess, &world);
        PURR_REQUIRE(purr_game_api.predict_inputs(&guess, &keep));
        purr_world_tick(&guess);
        // The guess creates no .up edge, but the game's own saved bool sees the reset.
        PURR_CHECK(guess.Seen.releases == 0 && guess.Seen.manualReleases == 1);
        PURR_CHECK(guess.Seen.launches == 0 && guess.Seen.wasHolding);
    }
    purr_world_set_server_input(&world, (Controls){0});
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.releases == 1 && world.Seen.manualReleases == 1);
    PURR_CHECK(world.Seen.launches == 1);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.launches == 1);
    purr_world_free(&guess);
    purr_world_free(&world);
}
