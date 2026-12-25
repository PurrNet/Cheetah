#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// One guard (game.purr) runs its machine a tick at a time; the host sets its state between ticks and reads what ran:
// "x0" an exit of state 0, "e1" an enter of state 1, "t1" a tick of state 1.

static purr_world w;
static int seen; // log entries read so far

static const char *tick(void)
{
    static char text[96];
    text[0] = 0;
    purr_world_tick(&w);
    const int n = purr_list_count(w.Script.log);
    for (int i = seen; i < n; i++)
    {
        const int entry = *(const int32_t *)purr_list_at(w.Script.log, i, sizeof(int32_t));
        char one[12];
        const char kind = entry / 100 == 1 ? 'x' : entry / 100 == 2 ? 'e' : 't';
        snprintf(one, sizeof one, "%s%c%d", text[0] ? "," : "", kind, entry % 100);
        strncat(text, one, sizeof text - strlen(text) - 1);
    }
    seen = n;
    return text;
}

static void start(void)
{
    purr_world_init(&w, 1.0f / 60.0f);
    seen = 0;
}

// Ticks until the guard runs (the first tick spawns it), giving what it ran
static const char *first(void)
{
    for (int i = 0; i < 4; i++)
    {
        const char *ran = tick();
        if (ran[0]) return ran;
    }
    return "";
}

PURR_TEST(statemachines_the_first_run_enters_the_state_then_ticks_it)
{
    start();
    PURR_CHECK(strcmp(first(), "e0,t0") == 0); // nothing to leave: enter, then the same tick's tick
    PURR_CHECK(strcmp(tick(), "t0") == 0);
    PURR_CHECK(strcmp(tick(), "t0") == 0);
}

PURR_TEST(statemachines_a_state_set_leaves_the_old_then_enters_the_new)
{
    start();
    first();
    w.Script.set = 1;
    PURR_CHECK(strcmp(tick(), "x0,e1,t1") == 0);
    PURR_CHECK(strcmp(tick(), "t1") == 0);
    w.Script.set = 1; // set to what it is: nothing happens
    PURR_CHECK(strcmp(tick(), "t1") == 0);
}

PURR_TEST(statemachines_a_state_set_in_an_enter_is_entered_at_the_next_run)
{
    start();
    first();
    w.Script.set = 2;
    PURR_CHECK(strcmp(tick(), "x0,e2,t2") == 0); // Bounce's enter sets Patrol: its own tick still runs
    PURR_CHECK(strcmp(tick(), "x2,e0,t0") == 0);
}

PURR_TEST(statemachines_restart_enters_the_same_state_again)
{
    start();
    first();
    w.Script.restart = true;
    PURR_CHECK(strcmp(tick(), "x0,e0,t0") == 0);
    PURR_CHECK(strcmp(tick(), "t0") == 0);
}

PURR_TEST(statemachines_ticks_in_counts_from_the_enter)
{
    start();
    first();
    PURR_CHECK(w.Script.ticksIn == 0);
    tick();
    tick();
    PURR_CHECK(w.Script.ticksIn == 2);
    w.Script.set = 1;
    tick();
    PURR_CHECK(w.Script.ticksIn == 0);
    tick();
    PURR_CHECK(w.Script.ticksIn == 1);
}

// A value no state is given for is a state with no methods: leaving the old one, and counting its ticks
PURR_TEST(statemachines_a_value_with_no_state_is_a_state_of_its_own)
{
    start();
    first();
    w.Script.set = 3;
    PURR_CHECK(strcmp(tick(), "x0") == 0); // Patrol left, nothing to enter or tick
    PURR_CHECK(w.Script.ticksIn == 0);
    tick();
    tick();
    PURR_CHECK(w.Script.ticksIn == 2);
    w.Script.set = 1;
    PURR_CHECK(strcmp(tick(), "e1,t1") == 0); // nothing of Lost's to leave
    PURR_CHECK(w.Script.ticksIn == 0);
}
