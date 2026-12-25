#include "game.h"
#include "purr_test.h"

PURR_TEST(a_game_declares_the_names_the_engine_had_for_draws_and_sounds)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Board.checks == 4);
    PURR_CHECK(world.Board.shape.at.x == 1.0f && world.Board.shape.at.y == 2.0f);
    PURR_CHECK(world.Board.theme.size == 12 && world.Board.control.id == 7 && world.Board.effect.id == 3);
    PURR_CHECK(world.Board.sound.volume == 0.5f && world.Board.samples.left == 0.25f && world.Board.wrapped == 0.5f);
    PURR_CHECK(world.Board.gui.open == 1 && world.Board.layout.rows == 4 && world.Board.drawn.count == 9);
    PURR_CHECK(world.Board.screen.size.x == 640 && world.Board.screen.size.y == 360);
    PURR_CHECK(world.Board.cursor.at.x == 3.0f && world.Board.cursor.at.y == 4.0f && world.Board.cursor.locked);
    // Declarations named frag, vert, compute and audio
    PURR_CHECK(world.Board.frag == 8 && world.Board.audio == 3.0f && world.Board.vert.frag == 8 && world.Board.vert.compute == 0.5f);
    purr_world_free(&world);
}
