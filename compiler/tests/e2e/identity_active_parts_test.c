// A player's stick with a blade for each pose, each a child whose collider is part of the player's body, turned off and
// on through plain GameObject fields, as the C# front end lowers it (compiler/csharp/tests/identity-active-parts, whose
// expected Purr this game is): the blade that's off leaves the body, and the puck on it falls to the floor and hears no
// exit; the other blade's stays where it is; and the blade turned on again is back, over the puck it dropped.
#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles as the Setup's spawns are recorded: the floor and the player are the first two
static purr_entity UP, DOWN, UP_PUCK, DOWN_PUCK;

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static float height(purr_entity puck) { return purr_get_Box3D_Body(&world, puck).position.y; }
static int near(float a, float b) { return a - b < 0.05f && b - a < 0.05f; }
static int on(purr_entity blade) { return !purr_has_UnityEngine_Inactive(&world, blade) && !purr_has_Box3D_Off(&world, blade); }
static int in_body(purr_entity blade) { return !purr_get_Box3D_Box(&world, blade).off; }

PURR_TEST(identity_active_parts_a_blade_turned_off_leaves_the_players_body)
{
    purr_world_init(&world, 1.0f / 60.0f);
    UP = purr_entity_in_slot(&world.entities, 3);
    DOWN = purr_entity_in_slot(&world.entities, 4);
    UP_PUCK = purr_entity_in_slot(&world.entities, 5);
    DOWN_PUCK = purr_entity_in_slot(&world.entities, 6);
    ticks(9);
    PURR_CHECK(on(UP) && on(DOWN) && in_body(UP) && in_body(DOWN));
    PURR_CHECK(near(height(UP_PUCK), 2.625f) && near(height(DOWN_PUCK), 2.625f));
    PURR_CHECK(purr_get_Puck(&world, UP_PUCK).enters == 1);
    ticks(81); // The stick is lowered in the tenth
    PURR_CHECK(!on(UP) && on(DOWN) && !in_body(UP) && in_body(DOWN));
    PURR_CHECK(near(height(UP_PUCK), 0.125f) && near(height(DOWN_PUCK), 2.625f));
    PURR_CHECK(purr_get_Puck(&world, UP_PUCK).exits == 0); // None from the blade, as it went off
    PURR_CHECK(purr_get_Puck(&world, UP_PUCK).enters == 2); // The blade, then the floor
    ticks(90); // Raised in the hundredth
    PURR_CHECK(on(UP) && !on(DOWN) && in_body(UP) && !in_body(DOWN));
    PURR_CHECK(near(height(UP_PUCK), 0.125f) && near(height(DOWN_PUCK), 0.125f));
    PURR_CHECK(purr_get_Puck(&world, DOWN_PUCK).exits == 0);
    purr_world_free(&world);
}
