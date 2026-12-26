// A Godot game's CharacterBody3D that tries its moves before it makes them (godot_test_moves_character.purr): a step stops
// one along the floor and not one from a meter up, move_and_collide's test says how far, and nothing moves for it

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(godot_test_moves_of_a_character)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    TestMovesCharacter m = {0};
    Box3D_Body body = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_TestMovesCharacter(&world, e)) continue;
        m = purr_get_TestMovesCharacter(&world, e);
        body = purr_get_Box3D_Body(&world, e);
    }
    printf("    climbed %d free %d met %.6g; at (%.6g, %.6g)\n", m.climbed, m.free, (double)m.met, (double)body.position.x, (double)body.position.y);
    PURR_CHECK(m.climbed && m.free && m.met > 0.95f && m.met < 1.1f);
    PURR_CHECK(body.position.x == 0.0f && body.position.y == 1.01f);
    purr_world_free(&world);
}
