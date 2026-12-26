// A Godot game's RigidBody3D that tries its moves (godot_test_moves.purr), as Godot 4.7.2 answered the same scene: at
// rest on a floor, a move down is stopped and one along it isn't, a wall is met where the body's own mask has it, an
// Area never is, and nothing moves for being asked

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(godot_test_moves_answers_as_godot)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 90; i++) purr_world_tick(&world);
    TestMoves3D m = {0};
    Box3D_Body body = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_TestMoves3D(&world, e)) continue;
        m = purr_get_TestMoves3D(&world, e);
        body = purr_get_Box3D_Body(&world, e);
    }
    printf("    grounded %d along %d lifted %d elsewhere %d none %d; ahead %.6g, normal (%.6g, %.6g); at (%.6g, %.6g)\n", m.grounded, m.along,
           m.lifted, m.elsewhere, m.none, (double)m.ahead, (double)m.wall.x, (double)m.wall.y, (double)body.position.x, (double)body.position.y);
    PURR_CHECK(m.grounded && !m.along && !m.lifted && m.elsewhere && m.none);
    PURR_CHECK(fabsf(m.ahead - 4.0f) < 0.03f && m.wall.x < -0.99f);
    PURR_CHECK(fabsf(body.position.x) < 0.01f);
    PURR_CHECK(m.kept == 1);
    purr_world_free(&world);
}
