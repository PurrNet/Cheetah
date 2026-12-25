#include <stdlib.h>
#include "game.h"
#include "purr_test.h"

static int property_order;
int PropertyIndex(void) { property_order = property_order % 100000 * 10 + 1; return 0; }
void PropertyGet(void) { property_order = property_order % 100000 * 10 + 2; }
int PropertyRhs(void) { property_order = property_order % 100000 * 10 + 3; return 5; }
void PropertySet(int value) { property_order = property_order % 100000 * 10 + 4; (void)value; }

PURR_TEST(properties_get_set_compound_and_steps)
{
    static purr_world world;
    property_order = 0;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Results.before == 8);
    PURR_CHECK(world.Results.after == 9);
    PURR_CHECK(world.Results.sum == 17);
    PURR_CHECK(purr_has_Meter(&world, world.Results.identity));
    PURR_CHECK(world.Results.position.x == 14 && world.Results.position.y == 9 && world.Results.position.z == 16);
    PURR_CHECK(world.Results.queried.x == 14 && world.Results.queried.y == 9 && world.Results.queried.z == 16);
    PURR_CHECK(world.Results.direct.x == 6 && purr_abs_f(world.Results.direct.y - 8) < 0.00001f && world.Results.direct.z == 10);
    PURR_CHECK(world.Results.current.x == 12 && world.Results.current.y == 6 && world.Results.current.z == 12);
    PURR_CHECK(world.Results.ordered == 18 && property_order == 1234);
    PURR_CHECK(world.Results.heap == 19);
    purr_world_free(&world);
}

PURR_TEST(properties_keep_verified_query_and_local_worlds)
{
    static purr_world predicted, verified;
    static purr_local local;
    static purr_views views;
    purr_world_init(&predicted, 1.0f);
    purr_world_init(&verified, 1.0f);
    purr_local_init(&local);
    Transform root = purr_get_Transform(&verified, verified.Results.root);
    root.localPosition.x = 100;
    purr_set_Transform(&verified, verified.Results.root, root);
    purr_world_tick(&predicted);
    const uint64_t a = purr_world_hash(&predicted), b = purr_world_hash(&verified);
    purr_frame(&predicted, NULL, 1, &verified, NULL, 1, &local, &views);
    purr_frame(&predicted, NULL, 1, &verified, NULL, 1, &local, &views);
    PURR_CHECK(local.LocalResults.position.x == 30 && local.LocalResults.position.y == 2 && local.LocalResults.position.z == 3);
    PURR_CHECK(local.LocalResults.verified.x == 104 && local.LocalResults.verified.y == 9 && local.LocalResults.verified.z == 16);
    PURR_CHECK(local.LocalResults.query.x == 104 && local.LocalResults.query.y == 9 && local.LocalResults.query.z == 16);
    PURR_CHECK(purr_world_hash(&predicted) == a && purr_world_hash(&verified) == b);
    purr_world_free(&predicted);
    purr_world_free(&verified);
    purr_local_free(&local);
}

PURR_TEST(properties_singular_parent_replay_and_packing)
{
    static purr_world world, snapshot, decoded;
    purr_world_init(&world, 1);
    Transform root = purr_get_Transform(&world, world.Results.root);
    root.localScale = purr_f3_splat(0);
    purr_set_Transform(&world, world.Results.root, root);
    purr_world_copy(&snapshot, &world);
    purr_world_tick(&world);
    purr_world_tick(&snapshot);
    PURR_CHECK(world.Results.writtenLocal.x == 2 && world.Results.writtenLocal.y == 3 && world.Results.writtenLocal.z == 4);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&snapshot));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&decoded));
    purr_world_tick(&world);
    purr_world_tick(&decoded);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&decoded));
    free(bytes);
    purr_world_free(&world);
    purr_world_free(&snapshot);
    purr_world_free(&decoded);
}
