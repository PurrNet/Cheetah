// player_camera_reach.purr: a part of the camera in an input that the match gets to, by whatever way, stays as the tick
// had it, and every other part can be given after it. A world that was given all that is different is the one whose ticks
// had it, then and in every tick after: a way that was missed is a match that differs. READS: the parts the match gets to.

#include <stdio.h>

#include "game.h"
#include "purr/session.h"
#include "purr_test.h"

extern const purr_game purr_game_api;

enum { PLACE = 1, TURN = 2, LENS = 4, AFTER = 4 };

static purr_input seen_from(const int part)
{
    static purr_local local;
    static const purr_devices none;
    purr_local_init(&local);
    local.PurrCameraNow.camera.position = (purr_int3){part == PLACE ? 90000 : 5000, 180000, -100000};
    local.PurrCameraNow.camera.angles = (purr_int3){0, part == TURN ? 1 << 21 : 1 << 20, 0};
    local.PurrCameraNow.camera.lens.fieldOfView = part == LENS ? 9000 : 6000;
    purr_input in = purr_input_sample(&none, &local);
    purr_local_free(&local);
    in.held = 1;
    return in;
}

static void tick(purr_world *w, const purr_input *in)
{
    if (in) purr_game_api.set_input(w, purr_player_from_index(1), in);
    purr_world_tick(w);
}

static purr_world base, guess, real;

static bool has_part(const purr_input *a, const purr_input *b, const int part)
{
    return part == PLACE ? a->purrCamera.position.x == b->purrCamera.position.x
         : part == TURN ? a->purrCamera.angles.y == b->purrCamera.angles.y
                        : a->purrCamera.lens.fieldOfView == b->purrCamera.lens.fieldOfView;
}

PURR_TEST(player_camera_reach)
{
    PURR_CHECK((purr_game_api.give_unread != NULL) == (READS != (PLACE | TURN | LENS)));
    purr_world_init(&base, 1.0f / 60.0f);
    purr_world_tick(&base);
    purr_world_player_joined(&base, purr_player_from_index(0));
    purr_world_player_joined(&base, purr_player_from_index(1));
    const purr_input first = seen_from(0);
    for (int i = 0; i < AFTER; i++) tick(&base, &first);
    for (int part = PLACE; part <= LENS; part *= 2) {
        const purr_input other = seen_from(part);
        purr_input has;
        purr_game_api.copy_world(&guess, &base), purr_game_api.copy_world(&real, &base);
        tick(&guess, NULL), tick(&real, &other);
        if (purr_game_api.give_unread) purr_game_api.give_unread(&guess, 1, &other);
        purr_game_api.world_input(&guess, 1, &has);
        const bool given = has_part(&has, &other, part), read = (READS & part) != 0;
        bool same = true;
        for (int i = 0; i <= AFTER; i++) {
            if (i) tick(&guess, &other), tick(&real, &other);
            same = same && purr_game_api.hash_world(&guess) == purr_game_api.hash_world(&real);
        }
        if (given == read || given != same)
            printf("    part %d: %s by the match, %s after the tick, and the matches %s\n", part, read ? "read" : "not read",
                   given ? "given" : "not given", same ? "are the same" : "differ");
        PURR_CHECK(given == !read);
        PURR_CHECK(given == same);
        purr_game_api.free_world(&guess), purr_game_api.free_world(&real);
    }
    purr_world_free(&base);
}
