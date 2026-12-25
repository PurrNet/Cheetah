#include <stddef.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

_Static_assert(sizeof(LoadBytes) == 3, "one-byte lanes");
_Static_assert(sizeof(LoadPair) == 2, "two-byte lane");
_Static_assert(sizeof(LoadWide) == 24, "four-byte lanes include padding");
_Static_assert(offsetof(LoadWide, value) == 8 && offsetof(LoadWide, b) == 16, "canonical padded offsets");
_Static_assert(sizeof(LoadTag) == 1, "an empty component keeps its existing C byte");

static LoadWide wide(const double value)
{
    LoadWide result;
    memset(&result, 0, sizeof result);
    result.a = 7;
    result.value = value;
    result.b = 211;
    return result;
}

PURR_TEST(component_loads_copy_current_match_rows_and_complete_layouts)
{
    purr_world world = {0}, copy = {0};
    purr_world_init(&world, 0.1f);
    purr_world_tick(&world);
    const purr_entity selected = world.LoadProbe.selected;
    const LoadBytes bytes = purr_get_LoadBytes(&world, selected);
    const LoadPair pair = purr_get_LoadPair(&world, selected);
    PURR_CHECK(bytes.a == 17 && bytes.b == 93 && bytes.c == 241);
    PURR_CHECK(pair.a == 29 && pair.b == 157);
    const LoadWide before = wide(3.25);
    LoadWide actual = purr_get_LoadWide(&world, selected);
    PURR_CHECK(memcmp(&actual, &before, sizeof actual) == 0);
    PURR_CHECK(purr_get_LoadTag(&world, selected).purr_empty == 0);
    PURR_CHECK(purr_has_LoadOptional(&world, selected));
    PURR_CHECK(purr_get_LoadOptional(&world, selected).value == 2050);
    PURR_CHECK(!world.LoadProbe.found && world.LoadProbe.missing == 0 && world.LoadProbe.fallback == 19);

    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&copy, &world);
    const LoadWide changed = wide(-19.5);
    PURR_REQUIRE(purr_set_LoadWide(&world, selected, changed));
    actual = purr_get_LoadWide(&world, selected);
    PURR_CHECK(memcmp(&actual, &changed, sizeof actual) == 0);
    actual = purr_get_LoadWide(&copy, selected);
    PURR_CHECK(memcmp(&actual, &before, sizeof actual) == 0);
    PURR_CHECK(purr_world_hash(&copy) == hash);
    purr_world_tick(&world);
    PURR_CHECK(world.LoadProbe.seen == -19.5); // Alias World.Get reads the replacement page.

    const purr_entity absent[] = {{0}, world.LoadProbe.other,
        {selected.birth, selected.lineage ^ UINT64_C(1)}, {UINT64_MAX, UINT64_MAX}};
    const LoadWide zero = {0};
    for (size_t i = 0; i < sizeof absent / sizeof absent[0]; i++) {
        PURR_CHECK(!purr_has_LoadWide(&world, absent[i]));
        actual = purr_get_LoadWide(&world, absent[i]);
        PURR_CHECK(memcmp(&actual, &zero, sizeof actual) == 0);
    }
    PURR_CHECK(!purr_has_LoadOptional(&world, world.LoadProbe.absent));
    PURR_CHECK(purr_get_LoadOptional(&world, world.LoadProbe.absent).value == 0);
    purr_world_free(&copy);
    purr_world_free(&world);
}

PURR_TEST(component_loads_copy_local_rows_with_the_same_canonical_layout)
{
    purr_world world = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&world, 0.1f);
    purr_local_init(&local);
    for (int frame = 0; frame < 2; frame++)
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    const purr_entity selected = local.LoadLocalProbe.selected;
    const LoadBytes bytes = purr_get_purr_local_component_LoadBytes(&local, selected);
    const LoadPair pair = purr_get_purr_local_component_LoadPair(&local, selected);
    PURR_CHECK(bytes.a == 17 && bytes.b == 93 && bytes.c == 241);
    PURR_CHECK(pair.a == 29 && pair.b == 157);
    const LoadWide expected = wide(3.25);
    LoadWide actual = purr_get_purr_local_component_LoadWide(&local, selected);
    PURR_CHECK(memcmp(&actual, &expected, sizeof actual) == 0);
    PURR_CHECK(purr_get_purr_local_component_LoadTag(&local, selected).purr_empty == 0);
    const LoadWide changed = wide(27.75);
    PURR_REQUIRE(purr_set_purr_local_component_LoadWide(&local, selected, changed));
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.LoadLocalProbe.seen == 27.75);
    actual = purr_get_purr_local_component_LoadWide(&local, local.LoadLocalProbe.other);
    const LoadWide zero = {0};
    PURR_CHECK(memcmp(&actual, &zero, sizeof actual) == 0);
    purr_local_free(&local);
    purr_world_free(&world);
}
