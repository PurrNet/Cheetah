#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world copy;

// Whether two worlds hold the same: the same bytes and the same hash.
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

static bool has(const purr_world *w, const purr_text t, const char *part)
{
    const purr_str s = purr_text_read(&w->heap, t);
    const size_t n = strlen(part);
    for (int32_t i = 0; i + (int32_t)n <= s.bytes; i++) {
        if (memcmp(s.ptr + i, part, n) == 0) return true;
    }
    return false;
}

static int32_t int_at(const purr_list l, const int32_t i)
{
    const int32_t *p = purr_list_at(l, i, sizeof(int32_t));
    return p ? *p : -1;
}

PURR_TEST(text_arrays_keep_their_own_text)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    const purr_entity fox = purr_entity_in_slot(&world.entities, 1), cat = purr_entity_in_slot(&world.entities, 2);
    PURR_REQUIRE(purr_has_Named(&world, fox) && purr_has_Named(&world, cat));
    const Named a = purr_get_Named(&world, fox);
    const Named b = purr_get_Named(&world, cat);
    PURR_CHECK(reads(&world, a.names.at[0], "foxs") && reads(&world, a.names.at[1], "owls"));
    PURR_CHECK(reads(&world, b.names.at[0], "cats") && reads(&world, b.names.at[1], "dogs")); // From the field's default
    PURR_CHECK(reads(&world, a.tags.at[0].label, "foxs!"));                                  // A struct element's field, written where it is
    PURR_CHECK(reads(&world, a.tags.at[1].label, "owls") && a.tags.at[1].level == 1);     // A struct element, written whole
    PURR_CHECK(purr_list_count(a.counts.at[0]) == 1 && int_at(a.counts.at[0], 0) == 0);    // A list element, added to
    PURR_CHECK(purr_list_count(a.counts.at[1]) == 3 && int_at(a.counts.at[1], 2) == 3);    // ...and assigned
    PURR_CHECK(world.Log.kept == 2);
    PURR_CHECK(world.Log.ticks == 1);
    PURR_CHECK(reads(&world, world.Log.last.at[1], "tick 1") && reads(&world, world.Log.last.at[0], ""));
    PURR_CHECK(reads(&world, world.Log.grid.at[0].at[1], "b") && reads(&world, world.Log.grid.at[1].at[0], "cc"));
    PURR_CHECK(purr_list_count(world.Log.pairs) == 1);
    PURR_CHECK(has(&world, world.Log.shown, "tick 1"));
    PURR_CHECK(reads(&world, world.Log.joined, "ab"));
    PURR_CHECK(reads(&world, world.Log.outside, "") && reads(&world, world.Log.grid.at[0].at[0], "a")); // Nothing past the ends
    PURR_CHECK(purr_heaps_pending(&world.heap) == 0);
    // Forward structs, nested arrays in a list, T? fields
    PURR_CHECK(purr_list_count(world.Store.shelf.bags.at[0].parts) == 1);
    PURR_CHECK(reads(&world, world.Store.shelf.bags.at[0].label.text, "bag 0"));
    PURR_CHECK(reads(&world, world.Store.shelf.bags.at[1].label.text, "second"));
    PURR_CHECK(purr_list_count(world.Store.crates) == 1);

    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(!purr_has_Named(&world, cat)); // "dogsss": destroyed, its text released
    PURR_CHECK(world.Log.heard >= 4);
    PURR_CHECK(reads(&world, world.Log.grid.at[1].at[0], "cccc"));
    PURR_CHECK(purr_list_count(world.Log.pairs) == 3);
}

PURR_TEST(text_arrays_snapshot_and_repeat)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_copy(&copy, &world); // A snapshot, heap and all
    for (int i = 0; i < 6; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
    }
    PURR_CHECK(same(&world, &copy));
}

PURR_TEST(text_arrays_reuse_their_memory)
{
    // Once the names stop growing, each tick's new text reuses what was released
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 50; i++) purr_world_tick(&world);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 200; i++) purr_world_tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) == used);
    const Named a = purr_get_Named(&world, purr_entity_in_slot(&world.entities, 1));
    PURR_CHECK(reads(&world, a.names.at[0], "FOXSSSSSSS"));
}

static bool local_reads(const purr_local *l, const purr_text t, const char *expected)
{
    const purr_str s = purr_text_read(&l->heap, t);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

PURR_TEST(text_arrays_in_local_state_pack_and_unpack)
{
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local_reads(&local, local.Recent.words.at[0], "one") && local_reads(&local, local.Recent.words.at[1], "frame 1"));
    PURR_CHECK(purr_list_count(local.Recent.logs.at[1]) == 2);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_local_pack(&local, bytes, size) == size);
    purr_local_free(&local);
    purr_local_init(&local);
    PURR_REQUIRE(purr_local_unpack(&local, bytes, size));
    free(bytes);
    PURR_CHECK(local_reads(&local, local.Recent.words.at[0], "one") && local_reads(&local, local.Recent.words.at[1], "frame 1"));
    PURR_CHECK(local_reads(&local, local.Recent.words.at[2], "three"));
    PURR_CHECK(purr_list_count(local.Recent.logs.at[1]) == 2);
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views); // Goes on from what it unpacked
    PURR_CHECK(local_reads(&local, local.Recent.words.at[2], "frame 2"));
    purr_local_free(&local);
}
