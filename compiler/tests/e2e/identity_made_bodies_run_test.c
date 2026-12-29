// The PurrRigidbody of an object kept in a field in the tick that made it (compiler/csharp/tests/identity-made-bodies,
// whose lowered Purr this is). The body is there from the next tick, and the field names it: read, made kinematic and
// given a speed in the third. The Sign has no body, so the field that keeps the Sign's is null.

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

PURR_TEST(identity_made_bodies_run_names_the_body_from_the_next_tick)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Faceoff f = {0};
    for (int i = 0; i < 4 && !(find(&f) && f.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(find(&f) && f.ticks == 1);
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
    purr_world_free(&world);
}
