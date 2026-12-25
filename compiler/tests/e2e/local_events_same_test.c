#include "local_events_same.h"

// A game whose match sends events only local code handles: its world, and
// what its machines send, are those of the same game without them
// (local_events_same.h), whether a machine listens or not.

static purr_world world;
static purr_world base;
static purr_local local;
static purr_event_log events;
static purr_views views;

static void tick_quiet(purr_world *w)
{
    purr_world_tick(w);
}

static void tick_heard(purr_world *w)
{
    purr_world_tick_events(w, NULL, &events);
    purr_local_events(&local, &events);
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

PURR_TEST(local_events_cost_the_world_nothing)
{
    same_match_check(&world, &base, tick_quiet);
    purr_local_init(&local);
    same_match_check(&world, &base, tick_heard);
    // Every bounce was heard, and a push for each tick the second player pushed
    PURR_CHECK(local.Displayed.bounces == world.Field.bounces && local.Displayed.sure == local.Displayed.bounces);
    PURR_CHECK(local.Displayed.pushes == 38);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&base);
}

static void frame(const purr_client *first)
{
    const purr_view_worlds view = purr_client_view(first);
    purr_local_events(&local, &events);
    purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &local, &views);
}

PURR_TEST(local_events_cost_the_network_nothing)
{
    same_traffic_check(NULL, NULL);
    purr_local_init(&local);
    events = (purr_event_log){.taken = true};
    same_traffic_check(&events, frame);
    // It heard the bounces, each once, though it ran their ticks again, and
    // most of them confirmed (the last ones the server hadn't yet)
    PURR_CHECK(local.Displayed.bounces > 6 && local.Displayed.sure > 4 && local.Displayed.sure <= local.Displayed.bounces);
    PURR_CHECK(local.Displayed.pushes > 0);
    purr_event_log_free(&events);
    purr_local_free(&local);
}
