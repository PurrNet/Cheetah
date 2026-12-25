// player_camera.purr built for no other program: no host writes a camera and its input carries none, so
// PurrPlayerCamera.Of is zeros (the types are there because the game names them).

#include "game.h"
#include "purr_test.h"

PURR_TEST(player_camera_without_a_host_is_zeros)
{
    static purr_world world;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    const Seen s = world.Seen;
    PURR_CHECK(s.place.x == 0.0f && s.fov == 0.0f && s.far == 0.0f && s.turn.value.w == 0.0f && !s.ortho);
    purr_world_free(&world);
}
