// player_camera_unread.purr: what a match doesn't read of the camera in an input can be given to a world whose tick ran
// already (purr_game.give_unread), and that world is then the one that had the input before its tick. TURNS: the match
// reads how the camera is turned (player_camera_unread_turn.purr), so that stays as the tick had it.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/session.h"
#include "purr_test.h"

extern const purr_game purr_game_api;

#ifdef TURNS
enum { READS_TURN = 1 };
#else
enum { READS_TURN = 0 };
#endif

static purr_input seen_from(const int held, const int x, const int yaw, const int field_of_view)
{
    static purr_local local;
    static const purr_devices none;
    purr_local_init(&local);
    local.PurrCameraNow.camera.position = (purr_int3){x, 180000, -100000};
    local.PurrCameraNow.camera.angles = (purr_int3){0, yaw, 0};
    local.PurrCameraNow.camera.lens.fieldOfView = field_of_view;
    local.PurrCameraNow.camera.lens.orthographic = field_of_view == 0;
    purr_input in = purr_input_sample(&none, &local);
    purr_local_free(&local);
    in.held = held;
    return in;
}

static void tick(purr_world *w, const purr_input *in)
{
    if (in) purr_game_api.set_input(w, purr_player_from_index(1), in);
    purr_world_tick(w);
}

static purr_world base, guess, real;

static uint64_t hash(const purr_world *w) { return purr_game_api.hash_world(w); }

static void again(purr_world *w)
{
    purr_game_api.free_world(w);
    purr_game_api.copy_world(w, &base);
}

PURR_TEST(player_camera_unread_is_given_after_the_tick)
{
    PURR_REQUIRE(purr_game_api.give_unread);
    purr_world_init(&base, 1.0f / 60.0f);
    purr_world_tick(&base);
    purr_world_player_joined(&base, purr_player_from_index(0));
    purr_world_player_joined(&base, purr_player_from_index(1));
    purr_world_tick(&base);
    const purr_input first = seen_from(3, 5000, 1 << 20, 6000);
    tick(&base, &first);

    // It walked, and its lens changed: a guess that all stays is right but for that
    const purr_input walked = seen_from(3, 6234, 1 << 20, 0);
    again(&guess), again(&real);
    tick(&guess, NULL), tick(&real, &walked);
    PURR_CHECK(hash(&guess) != hash(&real));
    purr_game_api.give_unread(&guess, 1, &walked);
    PURR_CHECK(hash(&guess) == hash(&real));
    purr_input has;
    purr_game_api.world_input(&guess, 1, &has);
    PURR_CHECK(has.purrCamera.position.x == 6234 && has.purrCamera.lens.orthographic && has.held == 3);
    tick(&guess, NULL), tick(&real, NULL); // ...and goes on as that
    PURR_CHECK(hash(&guess) == hash(&real));

    // It looked about
    const purr_input turned = seen_from(3, 5000, 1 << 21, 6000);
    again(&guess), again(&real);
    tick(&guess, NULL), tick(&real, &turned);
    purr_game_api.give_unread(&guess, 1, &turned);
    PURR_CHECK((hash(&guess) == hash(&real)) == !READS_TURN);
    purr_game_api.world_input(&guess, 1, &has);
    PURR_CHECK(has.purrCamera.angles.y == (READS_TURN ? 1 << 20 : 1 << 21));

    // What the match reads is never given
    const purr_input pressed = seen_from(4, 5000, 1 << 20, 6000);
    again(&guess), again(&real);
    tick(&guess, NULL), tick(&real, &pressed);
    purr_game_api.give_unread(&guess, 1, &pressed);
    PURR_CHECK(hash(&guess) != hash(&real));
    purr_game_api.world_input(&guess, 1, &has);
    PURR_CHECK(has.held == 3);

    // The server's own input is after the last player's
    purr_game_api.give_unread(&guess, purr_game_api.max_players, &walked);
    purr_game_api.world_input(&guess, purr_game_api.max_players, &has);
    PURR_CHECK(has.purrCamera.position.x == 6234 && has.held == 0);
    purr_world_free(&base), purr_world_free(&guess), purr_world_free(&real);
}
