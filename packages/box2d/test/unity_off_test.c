// A static 2D body on an object that is off, which code slides by its Transform and then turns on (unity_off.purr, built
// with the package's Purr for a Unity project): the glue's StaticAtTransform moves the body
// while the package's Off has it out of Box2D's world, and it comes back where its Transform is,
// as Unity's collider of an object that is off does. Box2D moves a body that isn't enabled and leaves it out
// (b2Body_SetTransform: "the body could be disabled").

#include "unity_off.h"
#include "purr_test.h"

#include <stdio.h>

// bridge.c
bool b2t_body_in(int64_t id);

static purr_world world;

PURR_TEST(box2d_in_unity_a_static_body_moved_while_off_comes_back_where_its_transform_is)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 3 && world.Seen.gate.birth == 0; i++) purr_world_tick(&world); // Made as the first tick ends
    const purr_entity gate = world.Seen.gate;
    PURR_REQUIRE(purr_entity_alive(&world.entities, gate));
    // Off and slid, ticks 2 to 7: out of the world all the while, its body where its Transform is
    while (world.Seen.tick < 9) purr_world_tick(&world);
    PURR_CHECK(purr_has_Box2D_Off(&world, gate) && !b2t_body_in(purr_get_Box2D_Body(&world, gate).id));
    PURR_CHECK(purr_get_Transform(&world, gate).localPosition.x == 6.0f);
    PURR_CHECK(purr_get_Box2D_Body(&world, gate).position.x == 6.0f);
    // On in tick 10, and in Box2D's world where it was slid to from then: met there in every tick after, never where it
    // was saved, never while off
    while (world.Seen.tick < 20) purr_world_tick(&world);
    const Seen seen = world.Seen;
    printf("    the ray where it went first met it in tick %d, and in %d ticks\n", seen.firstThere, seen.there);
    PURR_CHECK(!purr_has_Box2D_Off(&world, gate) && b2t_body_in(purr_get_Box2D_Body(&world, gate).id));
    PURR_CHECK(seen.whileOff == 0 && seen.whereItWas == 0);
    PURR_CHECK(seen.firstThere > 10 && seen.firstThere <= 12 && seen.there == 20 - seen.firstThere + 1);
    PURR_CHECK(purr_get_Transform(&world, gate).localPosition.x == 6.0f && purr_get_Box2D_Body(&world, gate).position.x == 6.0f);
    purr_world_free(&world);
}
