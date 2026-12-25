#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world copy;

static purr_entity THING;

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

PURR_TEST(maps_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    const Results r = purr_get_Results(&world, THING);
    if (r.passed != r.checks) printf("first failed check: %d\n", r.firstFailure);
    PURR_CHECK(r.checks > 0 && r.passed == r.checks);
    const purr_str shown = purr_text_read(&world.heap, r.shown);
    const char *expected = "{8: 8} {1, 2, 7} {\"ann\": Stats { title = \"captain\", wins = 3 }, \"bob\": Stats { title = \"rookie!\", wins = 7 }}";
    PURR_CHECK(shown.bytes == (int32_t)strlen(expected) && memcmp(shown.ptr, expected, (size_t)shown.bytes) == 0);
    if (shown.bytes != (int32_t)strlen(expected) || memcmp(shown.ptr, expected, (size_t)shown.bytes) != 0) printf("shown: %.*s\n", (int)shown.bytes, shown.ptr);
    purr_world_free(&world);
}

// Maps live in the heap like lists: snapshots share and copy pages, and the
// same ticks give the same bytes and hashes.
PURR_TEST(maps_snapshot_and_hash_like_the_rest_of_the_world)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    purr_world_init(&copy, 1.0f);
    for (int i = 0; i < 20; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
    }
    PURR_CHECK(same(&world, &copy));
    purr_world snapshot = {0};
    purr_world_copy(&snapshot, &world);
    purr_world_tick(&world);
    PURR_CHECK(!same(&world, &snapshot));
    purr_world_tick(&copy);
    PURR_CHECK(same(&world, &copy));
    purr_world_free(&snapshot);
    purr_world_free(&world);
    purr_world_free(&copy);
}
