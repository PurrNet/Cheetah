#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world snapshot;

// The Main scene is slot 0, and Setup spawns crowd i in slot i + 1.
static purr_entity crowd(const purr_world *w, const uint32_t i)
{
    return purr_entity_in_slot(&w->entities, i + 1u);
}

static bool labelled(const purr_world *w, const uint32_t i, const char *expected)
{
    const Crowd c = purr_get_Crowd(w, crowd(w, i));
    if (!purr_has_Crowd(w, crowd(w, i))) return false;
    const purr_str s = purr_text_read(&w->heap, c.label);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

static void ticks(purr_world *w, const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

PURR_TEST(big_world_grows_past_the_old_limits)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Counts.spawned == 6000);
    PURR_CHECK(purr_world_entity_count(&world) == 6001);
    PURR_CHECK(labelled(&world, 4321, "crowd 4321"));
    ticks(&world, 200);
    PURR_CHECK(world.Counts.retired > 1000);
    PURR_CHECK(purr_world_entity_count(&world) == 6001u - (uint32_t)world.Counts.retired);
    const Crowd c = purr_get_Crowd(&world, crowd(&world, 1));
    PURR_REQUIRE(purr_has_Crowd(&world, crowd(&world, 1)));
    PURR_CHECK(c.value == 201.0f);
    PURR_CHECK(labelled(&world, 5999, "crowd 5999"));
    purr_world_free(&world);
}

// Rollback across thousands of rows: a snapshot keeps its state while the
// world it shares pages with goes on, and going back to it runs the same.
PURR_TEST(big_world_snapshots_keep_their_state)
{
    purr_world_init(&world, 1.0f);
    ticks(&world, 3);
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    ticks(&world, 40);
    const uint64_t after = purr_world_hash(&world);
    PURR_CHECK(after != before);
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    PURR_CHECK(purr_get_Crowd(&snapshot, crowd(&snapshot, 10)).value == 13.0f);
    PURR_CHECK(labelled(&snapshot, 10, "crowd 10"));

    purr_world_copy(&world, &snapshot);
    PURR_CHECK(purr_world_hash(&world) == before);
    ticks(&world, 40);
    PURR_CHECK(purr_world_hash(&world) == after);
    PURR_CHECK(purr_world_hash(&snapshot) == before);

    // Bytes and back: the same world
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    static uint8_t bytes[1u << 20];
    PURR_REQUIRE(size <= sizeof bytes);
    PURR_CHECK(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&snapshot, bytes, size));
    PURR_CHECK(purr_world_hash(&snapshot) == after);
    PURR_CHECK(!purr_world_unpack(&snapshot, bytes, size - 1u));
    purr_world_free(&world);
    purr_world_free(&snapshot);
}
