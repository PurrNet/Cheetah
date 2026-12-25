#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;

static Counter counter(void)
{
    return purr_get_Counter(&world, purr_entity_in_slot(&world.entities, 1));
}

PURR_TEST(actions_run_as_the_callers_code)
{
    purr_world_init(&world, 1.0f); // Loads Main, which spawns the counter
    purr_world_tick(&world);
    const Counter c = counter();
    PURR_REQUIRE(purr_has_Counter(&world, purr_entity_in_slot(&world.entities, 1)));
    PURR_CHECK(c.twice == 2);
    PURR_CHECK(c.never == 0);
    PURR_CHECK(c.when == 10);
    PURR_CHECK(c.seen == 5); // The caller's x, not Shadow's
    PURR_CHECK(c.bumps == 1 && c.seenBumps == 1);
    PURR_CHECK(c.outer == 2);
    PURR_CHECK(c.picked == 1 && c.afterPick == 0); // The break left the system's switch
    PURR_CHECK(c.returned == 1 && c.after == 0);   // The return left the system
}

PURR_TEST(actions_in_views_leave_their_blocks)
{
    purr_local_init(&local);
    purr_views_begin(&views, &devices);
    purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    // Returns' block and no more of it (1), Breaks' block and no more of it (2), what follows Breaks' switch (3),
    // then the view after them (4)
    PURR_CHECK(local.Leaving.order == 1234);
}
