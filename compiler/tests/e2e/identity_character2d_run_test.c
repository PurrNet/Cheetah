// The package's PurrCharacterController2D in a game written in C# (compiler/csharp/tests/identity-character2d, whose lowered
// Purr this is), run with the Box2D package at 50 ticks a second: a character its own object's class runs, makes jump and
// tunes, and one another object runs through a reference.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Hero)
FIND(Coach)
FIND(Lent)

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
}

// It gains speed as its class says, up to its top speed, and a jump takes it off the ground and lands
PURR_TEST(identity_character2d_run_its_own_class_runs_it)
{
    start();
    const purr_entity hero = find_Hero();
    PURR_REQUIRE(purr_has_Box2D_CharacterController(&world, hero));
    ticks(100);
    Box2D_CharacterController c = purr_get_Box2D_CharacterController(&world, hero);
    Hero h = purr_get_Hero(&world, hero);
    printf("    %.2f m/s at x = %.2f after 2 s\n", (double)c.groundSpeed, (double)purr_get_Box2D_Body(&world, hero).position.x);
    PURR_CHECK(c.isGrounded && fabsf(c.groundSpeed - 14) < 0.01f && fabsf(h.fastest - 14) < 0.01f && fabsf(h.was - 28) < 0.02f);
    PURR_CHECK(purr_get_Box2D_Body(&world, hero).position.x > 23 && h.highest < 0.6f);
    h.jumps = true;
    PURR_REQUIRE(purr_set_Hero(&world, hero, h));
    ticks(20);
    c = purr_get_Box2D_CharacterController(&world, hero);
    PURR_CHECK(!c.isGrounded && fabsf(c.velocity.x - 14) < 0.01f);
    ticks(80);
    h = purr_get_Hero(&world, hero);
    printf("    jumped %.2f m high\n", (double)h.highest);
    PURR_CHECK(purr_get_Box2D_CharacterController(&world, hero).isGrounded && h.highest > 3.4f && h.highest < 3.9f);
    purr_world_free(&world);
}

// Each setting its class sets is the character's
PURR_TEST(identity_character2d_run_tuned)
{
    start();
    const purr_entity hero = find_Hero();
    Hero h = purr_get_Hero(&world, hero);
    h.tuned = true;
    PURR_REQUIRE(purr_set_Hero(&world, hero, h));
    ticks(1);
    const Box2D_CharacterController c = purr_get_Box2D_CharacterController(&world, hero);
    PURR_CHECK(c.slopeLimit == 60 && c.stickSpeed == 6 && c.gravityScale == 2 && c.layerMask == 257);
    purr_world_free(&world);
}

// ...and another object's, through its reference
PURR_TEST(identity_character2d_run_another_objects)
{
    start();
    ticks(100);
    const purr_entity runs = find_Lent();
    const Coach coach = purr_get_Coach(&world, find_Coach());
    PURR_CHECK(coach.running == 1 && coach.grounded == 2);
    const float x = purr_get_Box2D_Body(&world, runs).position.x;
    printf("    at x = %.2f after 2 s\n", (double)x);
    PURR_CHECK(fabsf(x - 94) < 0.3f && fabsf(purr_get_Box2D_CharacterController(&world, runs).groundSpeed + 3) < 0.01f);
    purr_world_free(&world);
}
