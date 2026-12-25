#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// The game of compiler/csharp/tests/identity-view, lowered from C#: simulated classes with this machine's lines in
// `View(...)` lambdas, each sent as an event where it stands.
//
// Built twice: as it lowers (VIEW_LAMBDA, with view_lambda_heard.purr, whose local handlers hear the events), and from
// the same C# with every View deleted. Each prints its world's hash after every tick, and purrc_view_lambda_same
// holds the two against each other (shown_lines_same.cmake): a View never changes the simulation.

#define TICKS 120u

static purr_views views;

PURR_TEST(view_lambda_ticks)
{
    static purr_world world, quiet;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_init(&quiet, 1.0f / 30.0f);
    purr_local_init(&local);
    for (uint32_t tick = 0; tick < TICKS; tick++) {
        // One world with a machine listening, one with none: a tick is the same in both
        purr_world_tick_events(&world, NULL, &events);
        purr_world_tick(&quiet);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&quiet));
        purr_local_events(&local, &events);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        printf("shownlines %u hash %016" PRIx64 "\n", tick, purr_world_hash(&world));
    }
#ifdef VIEW_LAMBDA
    const ViewHeard *heard = &local.ViewHeard;
    printf("    hurt %d deaths %d early %d spawned %d mends %d amounts %d healed %d\n", heard->hurt, heard->deaths, heard->early, heard->spawned,
           heard->mends, heard->amounts, heard->healed);
    // Each fighter is struck every fourth tick, 30 times: the View before the `if` is heard each time
    PURR_CHECK(heard->hurt == 2 * 30);
    // The View under `if (hp <= 0)`: the fighter of 10 from its fourth Damage on, the fighter of 9 from its third.
    // With no server a tick is confirmed as it runs, so the confirmed hearing is the predicted one's every time
    const int32_t each = heard->hurt / 2;
    PURR_CHECK(heard->deaths == (each - 3) + (each - 2));
    PURR_CHECK(heard->early == heard->deaths);
    // The medic's View as its spawn's handler, once; and Mend's every sixth tick from the 36th, 14 times, handed
    // `amount` (twice the Damage's, 2 and 6 by turns) and `healed` after it was added to, as the line saw them
    PURR_CHECK(heard->spawned == 1);
    PURR_CHECK(heard->mends == 14 && heard->amounts == 7 * (2 + 6) && heard->healed == heard->amounts);
#endif
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&quiet);
}
