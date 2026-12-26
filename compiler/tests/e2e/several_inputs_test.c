// several_inputs.purr: a player's inputs come to the match each by its own Sample, bounds, Sanitize and Extrapolate, and
// go over the network as one value.

#include <math.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity first, second;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    first = purr_entity_in_slot(&world.entities, 1);
    second = purr_entity_in_slot(&world.entities, 2);
}

static purr_player_id player(const int index)
{
    return purr_player_from_index(index);
}

// What a player who set nothing sends
static purr_input none(void)
{
    return world.inputs[PURR_SERVER_INPUT];
}

PURR_TEST(several_inputs_are_each_sampled)
{
    static purr_local local;
    purr_local_init(&local);
    local.Stick.at = purr_f2(0.5f, -0.25f);
    local.Stick.trigger = true;
    purr_devices d = {0};
    purr_button_set(&d.keyboard.space, true);
    const purr_input in = purr_input_sample(&d, &local);
    PURR_CHECK(in.Walking.direction.x == 0.5f && in.Walking.direction.y == -0.25f && in.Walking.jump && !in.Walking.dash);
    PURR_CHECK(in.Walking.steps == 3); // From its default
    PURR_CHECK(in.Game_Aim.yaw == 20.0f && in.Game_Aim.fire && in.Game_Aim.turning == 0.0f);
    PURR_CHECK(in.Menu.page == 0);
    PURR_CHECK(in.purr_dev.keyboard.space.pressed); // What the match's code reads of the devices goes beside them
    purr_local_free(&local);
}

PURR_TEST(several_inputs_go_to_the_systems_that_take_them)
{
    start();
    purr_input in = none();
    in.Walking.direction = purr_f2(1.0f, 0.5f);
    in.Walking.jump = true;
    in.Game_Aim.yaw = 45.0f;
    in.Game_Aim.fire = true;
    in.Game_Aim.stance = Stance_Crouched;
    in.Menu.page = 7;
    purr_world_set_input(&world, player(0), in);
    purr_world_tick(&world);
    purr_world_tick(&world);
    Body body = purr_get_Body(&world, first);
    Gun gun = purr_get_Gun(&world, first);
    Both both = purr_get_Both(&world, first);
    PURR_CHECK(body.at.x == 2.0f && body.at.y == 1.0f && body.jumps == 1); // Held for two ticks, down in one
    PURR_CHECK(gun.yaw == 45.0f && gun.shots == 1 && gun.releases == 0 && gun.crouched == 2);
    PURR_CHECK(both.at.x == 1.0f && both.yaw == 45.0f && both.page == 7);

    // One lets go while the other stays held
    in.Game_Aim.fire = false;
    purr_world_set_input(&world, player(0), in);
    purr_world_tick(&world);
    body = purr_get_Body(&world, first);
    gun = purr_get_Gun(&world, first);
    PURR_CHECK(body.at.x == 3.0f && body.jumps == 1 && gun.shots == 1 && gun.releases == 1);

    // The other player's are their own, and the server's the defaults
    PURR_CHECK(purr_get_Body(&world, second).at.x == 0.0f && purr_get_Gun(&world, second).yaw == 10.0f);
    PURR_CHECK(world.Server.steps == 2 && world.Server.yaw == 10.0f);
    in.Game_Aim.yaw = -30.0f;
    in.Walking.steps = 4;
    purr_world_set_server_input(&world, in);
    purr_world_tick(&world);
    PURR_CHECK(world.Server.steps == 4 && world.Server.yaw == -30.0f);
    purr_world_free(&world);
}

PURR_TEST(several_inputs_are_each_held_to_their_bounds)
{
    start();
    purr_input in = none();
    in.Walking.direction = purr_f2(9.0f, NAN);
    in.Walking.steps = 50;
    in.Game_Aim.yaw = INFINITY;
    in.Game_Aim.turning = NAN;
    memset(&in.Game_Aim.stance, 0x55, sizeof in.Game_Aim.stance);
    purr_world_set_input(&world, player(0), in);
    const purr_input *got = &world.inputs[0];
    PURR_CHECK(got->Walking.direction.x == 1.0f && got->Walking.direction.y == 0.0f && got->Walking.steps == 5);
    PURR_CHECK(got->Game_Aim.yaw == 10.0f && got->Game_Aim.turning == 0.0f); // Each field's own default
    PURR_CHECK(got->Game_Aim.stance == Stance_Standing);
    in.Game_Aim.yaw = 1000.0f;
    purr_world_set_input(&world, player(0), in);
    PURR_CHECK(world.inputs[0].Game_Aim.yaw == 180.0f);
    purr_world_free(&world);
}

PURR_TEST(several_inputs_say_when_their_player_saw_the_match)
{
    start();
    PURR_REQUIRE(purr_game_api.set_view_time != NULL && purr_game_api.view_time != NULL);
    purr_input in = none();
    purr_game_api.set_view_time(&in, (purr_view_time){.tick = 9, .alpha = 0.5f, .valid = true});
    const purr_view_time said = purr_game_api.view_time(&in);
    PURR_CHECK(said.tick == 9 && said.alpha == 0.5f && said.valid);
    purr_world_set_input(&world, player(0), in);
    purr_world_tick(&world);
    const Both both = purr_get_Both(&world, first);
    PURR_CHECK(both.walked.tick == 9 && both.walked.alpha == 0.5f && both.walked.valid);
    PURR_CHECK(both.aimed.tick == 9 && both.aimed.alpha == 0.5f && both.aimed.valid);
    PURR_CHECK(both.taken.tick == 9 && both.taken.alpha == 0.5f && both.taken.valid);
    PURR_CHECK(!purr_get_Both(&world, second).aimed.valid);
    purr_world_free(&world);
}

PURR_TEST(several_inputs_are_each_guessed)
{
    start();
    purr_input in = none();
    in.Walking.direction = purr_f2(1.0f, 0.0f);
    in.Walking.dash = true;
    in.Game_Aim.yaw = 100.0f;
    in.Game_Aim.turning = 30.0f;
    in.Game_Aim.fire = true;
    in.Menu.page = 3;
    purr_world_set_input(&world, player(0), in);
    purr_world_set_input(&world, player(1), in);
    purr_player_set keep = {0};
    purr_players_add(&keep, 1);

    // [DontExtrapolate] of one, Extrapolate and Sanitize of the other, and the rest repeats
    PURR_REQUIRE(purr_game_api.predict_inputs != NULL && purr_game_api.predict_inputs(&world, &keep));
    const purr_input *guess = &world.inputs[0];
    PURR_CHECK(!guess->Walking.dash && guess->Walking.direction.x == 1.0f && guess->Game_Aim.yaw == 130.0f);
    PURR_CHECK(guess->Game_Aim.fire && guess->Menu.page == 3);
    PURR_CHECK(world.inputs[1].Walking.dash && world.inputs[1].Game_Aim.yaw == 100.0f); // Known, so not guessed
    PURR_CHECK(purr_game_api.predict_inputs(&world, &keep) && purr_game_api.predict_inputs(&world, &keep));
    PURR_CHECK(world.inputs[0].Game_Aim.yaw == 180.0f);

    // Gone on long enough: the defaults but for the [Absolute] fields of any of them
    PURR_REQUIRE(purr_game_api.let_go_inputs != NULL && purr_game_api.let_go_inputs(&world, &keep));
    PURR_CHECK(guess->Walking.direction.x == 0.0f && guess->Walking.steps == 2 && guess->Menu.page == 0);
    PURR_CHECK(guess->Game_Aim.yaw == 180.0f && guess->Game_Aim.fire && guess->Game_Aim.turning == 0.0f);
    PURR_CHECK(world.inputs[1].Walking.direction.x == 1.0f);

    // One who left lets go of the buttons too
    purr_world_player_left(&world, player(1));
    PURR_CHECK(world.inputs[1].Walking.direction.x == 0.0f && world.inputs[1].Game_Aim.yaw == 100.0f);
    PURR_CHECK(!world.inputs[1].Game_Aim.fire);
    purr_world_player_joined(&world, player(1));
    PURR_CHECK(world.inputs[1].Game_Aim.yaw == 10.0f);
    purr_world_free(&world);
}

PURR_TEST(several_inputs_are_packed_as_one)
{
    start();
    PURR_CHECK(purr_game_api.input_size == sizeof(purr_input));
    purr_input before = none(), in = before;
    in.Walking.direction = purr_f2(0.125f, 1.0f);
    in.Walking.jump = true;
    in.Game_Aim.yaw = -77.5f;
    in.Game_Aim.stance = Stance_Crouched;
    in.Menu.page = -12;
    uint8_t bytes[512];
    purr_input got;
    memset(&got, 0xCD, sizeof got);
    uint32_t size = purr_game_api.write_input(&in, bytes, sizeof bytes);
    PURR_REQUIRE(size > 0 && purr_game_api.read_input(bytes, size, &got));
    PURR_CHECK(memcmp(&got, &in, sizeof in) == 0);
    size = purr_game_api.write_input_delta(&in, &before, bytes, sizeof bytes);
    memset(&got, 0xCD, sizeof got);
    PURR_REQUIRE(size > 0 && purr_game_api.read_input_delta(bytes, size, &before, &got));
    PURR_CHECK(memcmp(&got, &in, sizeof in) == 0);
    PURR_CHECK(purr_game_api.write_input_delta(&in, &in, bytes, sizeof bytes) <= 4u); // Unchanged ones cost a bit a value
    purr_world_free(&world);
}
