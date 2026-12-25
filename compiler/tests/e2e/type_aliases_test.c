#include <stdlib.h>
#include "game.h"
#include "purr_test.h"

PURR_TEST(type_aliases_use_canonical_values_storage_and_lexical_names)
{
    purr_world world = {0}, copy = {0}, decoded = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.conversions == 49);
    PURR_CHECK(world.Probe.primitives == 73);
    PURR_CHECK(world.Probe.statics == 28);
    PURR_CHECK(world.Probe.values == 29);
    PURR_CHECK(world.Probe.foldForward == 2);
    PURR_CHECK(world.Probe.foldChecked == 2);
    PURR_CHECK(world.Probe.foldAlias == 4);
    PURR_CHECK(world.Probe.containers == 28);
    PURR_CHECK(world.Probe.forward == 17);
    PURR_CHECK(world.Probe.worldValue == 711);
    PURR_CHECK(world.Probe.queries == 3);
    PURR_CHECK(world.Probe.lexical == 63);
    const AliasTypes_Unit unit = purr_get_AliasTypes_Unit(&world, world.Probe.selected);
    PURR_CHECK(unit.pair.left == 3 && unit.pair.right == 8);
    PURR_CHECK(unit.value.ok && unit.value.value == 7);
    PURR_CHECK(sizeof(AliasTypes_State) == sizeof(uint8_t));

    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&decoded) == hash);
    purr_world_tick(&copy);
    purr_world_tick(&decoded);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&decoded));
    PURR_CHECK(purr_world_hash(&world) == hash);
    purr_world_free(&decoded);
    purr_world_free(&copy);
    purr_world_free(&world);
}

PURR_TEST(type_aliases_forward_callables_and_another_namespaces_struct)
{
    purr_world world = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&world);
    for (int frame = 0; frame < 2; frame++) {
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
        PURR_CHECK(local.LocalProbe.frames == frame + 1);
        PURR_CHECK(local.LocalProbe.result == 23);
        PURR_CHECK(local.LocalProbe.forwardResult == 6);
        PURR_CHECK(local.LocalProbe.imported == 10); // AliasForeign.Stage's convert, by the file's alias of it
        PURR_CHECK(local.LocalProbe.corners == 4);   // Three Corners, which are Vertex, and the second's x
        PURR_CHECK(purr_world_hash(&world) == hash);
    }
    purr_local_free(&local);
    purr_world_free(&world);
}
