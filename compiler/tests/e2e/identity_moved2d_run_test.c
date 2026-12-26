// identity_moved_run_test.c in 2D (compiler/csharp/tests/identity-moved2d), run with the Box2D package on what the bake
// writes of a Unity prefab (identity_moved2d_run_yard.tprefab): the stick 3 meters up, the door's panel a quarter turn
// about, the body's object 20 meters along. The scripts ask by a point where each collider is. 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity poker_entity(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Poker(&world, e)) return e;
    }
    return (purr_entity){0};
}

static Poker poker(void) { return purr_get_Poker(&world, poker_entity()); }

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
    while (poker().ticks < to) purr_world_tick(&world);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
}

PURR_TEST(identity_moved2d_run_a_stick_poked_out)
{
    start();
    tick_to(4);
    PURR_CHECK(poker().home && !poker().poked);
    tick_to(6);
    PURR_CHECK(!poker().home && poker().poked);
    tick_to(11);
    PURR_CHECK(poker().home && !poker().poked);
    purr_world_free(&world);
}

PURR_TEST(identity_moved2d_run_a_door_turned)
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

PURR_TEST(identity_moved2d_run_a_body_put_elsewhere)
{
    start();
    tick_to(40);
    PURR_CHECK(fabsf(purr_get_Box2D_Body(&world, poker_entity()).position.x - 20.0f) < 0.001f);
    PURR_CHECK(poker().home);
    purr_world_free(&world);
}
