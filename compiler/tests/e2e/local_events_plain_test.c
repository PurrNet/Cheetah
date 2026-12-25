#include "local_events_same.h"

static purr_world world;
static purr_world base;

static void tick(purr_world *w)
{
    purr_world_tick(w);
}

// The game without events for local code: the same world as with them
PURR_TEST(local_events_plain_match_is_the_same)
{
    same_match_check(&world, &base, tick);
    purr_world_free(&world);
    purr_world_free(&base);
}

// ...and the same bytes between its machines
PURR_TEST(local_events_plain_traffic_is_the_same)
{
    same_traffic_check(NULL, NULL);
}
