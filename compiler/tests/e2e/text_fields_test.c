#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world copy;

// Whether two worlds hold the same: the same bytes (purr_world_pack, which
// leaves out where their pages are), and the same hash.
static bool same(const purr_world *a, const purr_world *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size);
    uint8_t *y = malloc(size);
    purr_world_pack(a, x, size);
    purr_world_pack(b, y, size);
    const bool equal = memcmp(x, y, size) == 0;
    free(x);
    free(y);
    return equal && purr_world_hash(a) == purr_world_hash(b);
}

static bool reads(const purr_world *w, const purr_text t, const char *expected)
{
    const purr_str s = purr_text_read(&w->heap, t);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

PURR_TEST(text_fields_keep_their_own_text)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    const Named cat = purr_get_Named(&world, purr_entity_in_slot(&world.entities, 1));
    const Named nobody = purr_get_Named(&world, purr_entity_in_slot(&world.entities, 2));
    PURR_REQUIRE(purr_has_Named(&world, purr_entity_in_slot(&world.entities, 1)) && purr_has_Named(&world, purr_entity_in_slot(&world.entities, 2)));
    PURR_CHECK(reads(&world, cat.name, "cats"));
    PURR_CHECK(reads(&world, cat.tag.label, "pet!") && cat.tag.level == 2);
    PURR_CHECK(reads(&world, nobody.name, "nobodys"));
    PURR_CHECK(reads(&world, nobody.tag.label, "!"));
    PURR_CHECK(world.Log.renames == 2);
    PURR_CHECK(world.Log.kept == 2);
    PURR_CHECK(world.Log.heard == 2);
    PURR_CHECK(reads(&world, world.Log.last, "nobodys said hi"));
    PURR_CHECK(reads(&world, world.Log.status, "tick 0"));
    PURR_CHECK(purr_heaps_pending(&world.heap) == 0);

    purr_world_tick(&world);
    PURR_CHECK(!purr_has_Named(&world, purr_entity_in_slot(&world.entities, 2))); // Destroyed, its text released
    PURR_CHECK(reads(&world, world.Log.last, "nobodyss said hi"));
    PURR_CHECK(world.Log.heard == 4);
}

PURR_TEST(text_fields_snapshot_and_repeat)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_copy(&copy, &world); // A snapshot, heap and all
    for (int i = 0; i < 5; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
    }
    PURR_CHECK(same(&world, &copy));
}

PURR_TEST(text_fields_reuse_their_memory)
{
    // Once the names stop growing, every tick's new text reuses released blocks.
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 50; i++) purr_world_tick(&world);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 200; i++) purr_world_tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) == used);
    const Named cat = purr_get_Named(&world, purr_entity_in_slot(&world.entities, 1));
    PURR_REQUIRE(purr_has_Named(&world, purr_entity_in_slot(&world.entities, 1)));
    PURR_CHECK(reads(&world, cat.name, "CATSSSSSSSSS"));
    purr_world_print(&world);
}
