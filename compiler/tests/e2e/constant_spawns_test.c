#include "game.h"
#include "purr_test.h"
#include "purr/platform.h"

// The world after five ticks of the entities the lines make, one line at a time: what purrc made of them before
// their constants were data. A change of it says that they're others, in another order or known by something else.
#define AS_LINES 3006954538242377033ull

static purr_world world;
static purr_local local;
static purr_views views;

static uint64_t ticked(const purr_jobs *jobs, const int ticks)
{
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < ticks; i++) purr_world_tick_on(&world, jobs);
    return purr_world_hash(&world);
}

PURR_TEST(spawns_of_constants_are_the_entities_their_lines_make)
{
    const uint64_t hash = ticked(NULL, 5);
    PURR_CHECK(world.Seen.walls == 8);
    PURR_CHECK(world.Seen.trees == 7);
    PURR_CHECK(world.Seen.lit == 5 + 6 + 100 + 2 * 4); // Two cedars, and four that are lit of each
    PURR_CHECK(world.Seen.order == 264245);
    PURR_CHECK(hash == AS_LINES);
    purr_world_free(&world);
}

PURR_TEST(spawns_of_constants_are_the_same_on_threads)
{
    PURR_CHECK(ticked(purr_platform_jobs(), 5) == AS_LINES);
    purr_world_free(&world);
}

PURR_TEST(a_view_spawns_constants_of_its_machines)
{
    ticked(NULL, 1);
    purr_local_init(&local);
    for (int i = 0; i < 2; i++) purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Flown.sparks == 8);
    PURR_CHECK(local.Flown.order == 6053444); // 1 to 8, in base 9
    purr_local_free(&local);
    purr_world_free(&world);
}
