#include "game.h"
#include "purr_test.h"

// `with scene` and `without scene` in queries: whichever way a query's rows are gone through, they are those of the
// entities its scenes own. Main has 30 items worth 1, two arenas 40 and 8 worth 1000, the lobby 50 worth 1000000, and
// one worth 1000000000 left its scene (Scene.Keep). Tick 6 unloads the arenas.

#define IN_ARENAS (48 * INT64_C(1000))
#define IN_LOBBY (50 * INT64_C(1000000))
#define IN_MAIN INT64_C(30)
#define IN_NONE INT64_C(1000000000)
#define OUTSIDE (IN_LOBBY + IN_MAIN + IN_NONE)

static purr_world world, drawn, confirmed;
static purr_local local;
static purr_views views;

static void play(purr_world *w, const int ticks)
{
    purr_world_init(w, 1.0f / 60.0f);
    for (int i = 0; i < ticks; i++) purr_world_tick(w);
}

// What every way through the rows came to, with the arenas' items worth `inside` in all
static void check_got(const Got *got, const int64_t inside)
{
    PURR_CHECK(got->inside == inside);
    PURR_CHECK(got->outside == OUTSIDE);
    PURR_CHECK(got->both == IN_LOBBY);
    PURR_CHECK(got->neither == IN_MAIN + IN_NONE);
    PURR_CHECK(got->none == 0);
    PURR_CHECK(got->first == (inside ? 1000 : 0));
    PURR_CHECK(got->sought == inside);
    PURR_CHECK(got->soughtOut == OUTSIDE);
    PURR_CHECK(got->soughtFor == inside);
    PURR_CHECK(got->atOnce == inside);
    PURR_CHECK(got->handed == inside);
    PURR_CHECK(got->handedOut == OUTSIDE);
    PURR_CHECK(got->handedStrict == inside);
    PURR_CHECK(got->handedOn == inside);
    PURR_CHECK(got->handedSought == inside);
    PURR_CHECK(got->heard == inside);
    PURR_CHECK(got->heardBefore == inside);
    PURR_CHECK(got->tasked == inside);
    PURR_CHECK(got->before == inside);
    PURR_CHECK(got->edited == IN_LOBBY); // The lobby's alone were changed
    PURR_CHECK(got->lit + got->unlit == inside);
    PURR_CHECK(got->unmade == 0);
}

PURR_TEST(scene_queries_in_the_match)
{
    play(&world, 5);
    check_got(&world.Got, IN_ARENAS);
    // Of the 40 and the 8: every third is armed (14 and 3), every fifth is lit (8 and 2)
    PURR_CHECK(world.Got.armed == 17 * 1000);
    PURR_CHECK(world.Got.lit == 10 * 1000);
    PURR_CHECK(world.Got.litEveryone == 10);
    PURR_CHECK(world.Got.everyone == 48 + 2); // ...and the two arenas' own entities
}

// Once the arenas are gone no row is of one, and every other row is as it was
PURR_TEST(scene_queries_after_an_unload)
{
    play(&world, 10);
    check_got(&world.Got, 0);
    PURR_CHECK(world.Got.armed == 0 && world.Got.lit == 0 && world.Got.everyone == 0 && world.Got.litEveryone == 0);
}

// A view's rows, and those of the world the server confirmed, by that world's own scenes: the drawn one is past the
// unload here, and the confirmed one isn't there yet
PURR_TEST(scene_queries_in_views)
{
    play(&drawn, 5);
    play(&confirmed, 5);
    purr_local_init(&local);
    purr_frame(&drawn, NULL, 1.0f, &confirmed, NULL, 1.0f, &local, &views);
    const Drawn *seen = &local.Drawn;
    PURR_CHECK(seen->inside == IN_ARENAS && seen->outside == OUTSIDE && seen->sure == IN_ARENAS);
    PURR_CHECK(seen->sought == IN_ARENAS && seen->handed == IN_ARENAS);
    for (int i = 0; i < 5; i++) purr_world_tick(&drawn);
    purr_frame(&drawn, NULL, 1.0f, &confirmed, NULL, 1.0f, &local, &views);
    PURR_CHECK(seen->inside == 0 && seen->outside == OUTSIDE && seen->sure == IN_ARENAS);
    PURR_CHECK(seen->sureOwn == IN_ARENAS);
    PURR_CHECK(seen->sought == 0 && seen->handed == 0);
    // This machine's own scene has props 1 and 2, and 3 is Main's
    PURR_CHECK(seen->props == 1 + 2);
    PURR_CHECK(seen->otherProps == 3);
    purr_local_free(&local);
}

// A tick records the rows its events' local handlers go through: two handlers whose queries differ in their scenes
// alone each have their own
PURR_TEST(scene_queries_in_local_handlers)
{
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int i = 0; i < 4; i++) purr_world_tick_events(&world, NULL, &events);
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Drawn.heard == IN_ARENAS);
    PURR_CHECK(local.Drawn.heardOut == OUTSIDE);
    purr_event_log_free(&events);
    purr_local_free(&local);
}
