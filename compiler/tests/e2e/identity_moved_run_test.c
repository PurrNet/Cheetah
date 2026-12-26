// Colliders moved by their objects' Transforms from C# (compiler/csharp/tests/identity-moved, whose lowered Purr this
// is), run with the Box3D package on what the bake writes of a Unity prefab (identity_moved_run_yard.tprefab): a stick
// under a PurrRigidbody's object and one under a PurrCharacterController's, poked out by a helper method; a door's panel
// under another PurrRigidbody's, turned by the script on the door; and the first body's object put 20 meters along. The
// scripts' own rays say where each collider is. 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The Poker whose object has a body of Unity's kind, or (`walks`) a character controller, and its entity
static purr_entity poker_of(const bool walks)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Poker(&world, e) && purr_has_Box3D_CharacterController(&world, e) == walks) return e;
    }
    return (purr_entity){0};
}

static Poker poker(const bool walks) { return purr_get_Poker(&world, poker_of(walks)); }

static Door door(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Door(&world, e)) return purr_get_Door(&world, e);
    }
    return (Door){0};
}

static void tick_to(const int to)
{
    while (poker(false).ticks < to) purr_world_tick(&world);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
}

PURR_TEST(identity_moved_run_a_stick_poked_out)
{
    start();
    tick_to(4);
    PURR_CHECK(poker(false).home && !poker(false).poked);
    PURR_CHECK(!poker(true).poked);
    // Out on the fifth tick: a ray meets it there from the next, and nothing where it was
    tick_to(6);
    PURR_CHECK(!poker(false).home && poker(false).poked);
    PURR_CHECK(poker(true).poked);
    tick_to(9);
    PURR_CHECK(!poker(false).home && poker(false).poked && poker(true).poked);
    // Back on the tenth
    tick_to(11);
    PURR_CHECK(poker(false).home && !poker(false).poked);
    PURR_CHECK(!poker(true).poked);
    purr_world_free(&world);
}

PURR_TEST(identity_moved_run_a_door_turned)
{
    start();
    tick_to(4);
    PURR_CHECK(door().shut && !door().open);
    tick_to(6);
    PURR_CHECK(!door().shut && door().open);
    tick_to(11);
    PURR_CHECK(door().shut && !door().open);
    purr_world_free(&world);
}

// The body goes where its object is put, with the stick on it, and stays
PURR_TEST(identity_moved_run_a_body_put_elsewhere)
{
    start();
    tick_to(14);
    PURR_CHECK(fabsf(purr_get_Box3D_Body(&world, poker_of(false)).position.x) < 0.001f);
    tick_to(16);
    PURR_CHECK(fabsf(purr_get_Box3D_Body(&world, poker_of(false)).position.x - 20.0f) < 0.001f);
    PURR_CHECK(poker(false).home);
    tick_to(40);
    PURR_CHECK(fabsf(purr_get_Box3D_Body(&world, poker_of(false)).position.x - 20.0f) < 0.001f);
    PURR_CHECK(fabsf(purr_get_Transform(&world, poker_of(false)).localPosition.x - 20.0f) < 0.001f);
    PURR_CHECK(poker(false).home);
    purr_world_free(&world);
}
