#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world copy;

static purr_entity THING;

PURR_TEST(sort_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    const Results r = purr_get_Results(&world, THING);
    if (r.passed != r.checks) printf("first failed check: %d\n", r.firstFailure);
    PURR_CHECK(r.checks > 0 && r.passed == r.checks);
    const purr_str order = purr_text_read(&world.heap, r.order);
    PURR_CHECK(order.bytes == 20 && memcmp(order.ptr, "bob dee ann cid eve ", 20) == 0);
    purr_world_free(&world);
}

// Sorting is part of the simulation: two worlds that sort the same give the same hash.
PURR_TEST(sort_is_the_same_on_every_run)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    purr_world_init(&copy, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&copy);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&copy));
    purr_world_free(&world);
    purr_world_free(&copy);
}
