#include <stdio.h>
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

PURR_TEST(lists_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    const Results r = purr_get_Results(&world, purr_entity_in_slot(&world.entities, 1));
    PURR_REQUIRE(purr_has_Results(&world, purr_entity_in_slot(&world.entities, 1)));
    if (r.firstFailure) printf("    check %d failed\n", (int)r.firstFailure);
    PURR_CHECK(r.checks == 18);
    PURR_CHECK(r.passed == r.checks);
    PURR_CHECK(purr_scratch_mark() == 0);
}

PURR_TEST(lists_reuse_their_memory)
{
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 50; i++) purr_world_tick(&world);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 200; i++) purr_world_tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) == used);
    purr_world_print(&world);
}

PURR_TEST(lists_snapshot_and_repeat)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_copy(&copy, &world);
    for (int i = 0; i < 5; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
    }
    PURR_CHECK(same(&world, &copy));
}
