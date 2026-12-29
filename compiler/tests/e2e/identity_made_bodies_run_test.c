// The PurrRigidbody of an object kept in a field in the tick that made it (compiler/csharp/tests/identity-made-bodies,
// whose lowered Purr this is). The field names the body in that tick, and from then on: read, made kinematic and given a
// speed in the third. The Sign has no body, so the field that keeps the Sign's is null.
// What the lines right after an Instantiate set of the body is what it is made with, and the prefab's other values stay:
// the Puck's mass of 2 and its gravity scale of 0. The Sign gets no body, so the field that keeps that is null too.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool find(Faceoff *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Faceoff(&world, e)) continue;
        *out = purr_get_Faceoff(&world, e);
        return true;
    }
    return false;
}

PURR_TEST(identity_made_bodies_run_names_the_body_from_the_tick_that_made_it)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Faceoff f = {0};
    for (int i = 0; i < 4 && !(find(&f) && f.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(find(&f) && f.ticks == 1);
    PURR_CHECK(f.puckThere);
    PURR_CHECK(f.directThere);
    PURR_CHECK(f.throughThere);
    PURR_CHECK(f.namedThere);
    PURR_CHECK(!f.signThere);
    purr_world_tick(&world);
    PURR_REQUIRE(find(&f) && f.ticks == 2);
    PURR_CHECK(f.puckThere);
    PURR_CHECK(f.directThere);
    PURR_CHECK(f.throughThere);
    PURR_CHECK(f.namedThere);
    PURR_CHECK(!f.signThere);
    purr_world_tick(&world);
    PURR_REQUIRE(find(&f) && f.ticks == 3);
    PURR_CHECK(f.mass == 2);
    PURR_CHECK(purr_get_Box3D_Body(&world, f.puck).type == Box3D_BodyType_Kinematic);
    PURR_CHECK(purr_get_Box3D_Body(&world, f.direct).velocity.x == 1);
    PURR_CHECK(!f.signThere);
    const Box3D_Body frozen = purr_get_Box3D_Body(&world, f.frozen);
    PURR_CHECK(frozen.type == Box3D_BodyType_Kinematic);
    PURR_CHECK(frozen.velocity.y == 1);
    PURR_CHECK(frozen.gravityScale == 1);
    PURR_CHECK(frozen.mass == 2);
    PURR_CHECK(purr_get_Disc(&world, f.frozen).number == 5);
    const Box3D_Body thrown = purr_get_Box3D_Body(&world, f.thrown);
    PURR_CHECK(thrown.type == Box3D_BodyType_Dynamic);
    PURR_CHECK(thrown.velocity.x == 2);
    PURR_CHECK(thrown.gravityScale == 0);
    PURR_CHECK(thrown.mass == 3);
    PURR_CHECK(!purr_entity_alive(&world.entities, f.blank));
    int damped = 0, heavy = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Box3D_Body(&world, e)) continue;
        const Box3D_Body body = purr_get_Box3D_Body(&world, e);
        damped += body.linearDamping == 0.5f && body.mass == 2 && body.type == Box3D_BodyType_Dynamic && purr_get_Disc(&world, e).number == 7;
        heavy += body.mass == 9;
    }
    PURR_CHECK(damped == 1);
    PURR_CHECK(heavy == 1);
    purr_world_free(&world);
}
