#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Three walkers (game.purr) go through their trees a tick at a time; the host says what each leaf answers and reads which
// leaves ran, in order, for one walker a tick.

enum { RUNNING = 0, SUCCESS = 1, FAILURE = 2 };
enum { SEE, ATTACK, PATROL, STEP, REST };

static purr_world w;
static int seen; // log entries read so far

// One tick, and the leaves walker `which` ran in it, as "0,2" (empty: none)
static const char *tick(int which)
{
    static char text[64];
    text[0] = 0;
    purr_world_tick(&w);
    const int n = purr_list_count(w.Script.log);
    for (int i = seen; i < n; i++)
    {
        const int entry = *(const int32_t *)purr_list_at(w.Script.log, i, sizeof(int32_t));
        if (entry / 100 != which) continue;
        char one[12];
        snprintf(one, sizeof one, "%s%d", text[0] ? "," : "", entry % 100);
        strncat(text, one, sizeof text - strlen(text) - 1);
    }
    seen = n;
    return text;
}

static void start(int see, int attack, int patrol, int step, int rest)
{
    purr_world_init(&w, 1.0f / 60.0f);
    seen = 0;
    const int answers[5] = {see, attack, patrol, step, rest};
    for (int i = 0; i < 5; i++) w.Script.answers.at[i] = answers[i];
}

// Ticks until walker `which` runs something (the first tick spawns them), giving what it ran
static const char *first(int which)
{
    for (int i = 0; i < 4; i++)
    {
        const char *ran = tick(which);
        if (ran[0]) return ran;
    }
    return "";
}

PURR_TEST(behaviortrees_a_selector_falls_through_and_a_wait_holds_the_tree)
{
    start(FAILURE, SUCCESS, SUCCESS, SUCCESS, SUCCESS);
    PURR_CHECK(strcmp(first(0), "0,2") == 0); // can't see anyone: patrol, then wait 3 ticks
    PURR_CHECK(strcmp(tick(0), "") == 0);
    PURR_CHECK(strcmp(tick(0), "") == 0);
    PURR_CHECK(strcmp(tick(0), "") == 0); // the wait ends: the root succeeded
    PURR_CHECK(w.Script.last.at[0] == BehaviorTrees_Status_Success);
    PURR_CHECK(strcmp(tick(0), "0,2") == 0); // and starts again
}

PURR_TEST(behaviortrees_a_running_leaf_is_asked_again_and_nothing_before_it)
{
    start(SUCCESS, RUNNING, SUCCESS, SUCCESS, SUCCESS);
    PURR_CHECK(strcmp(first(0), "0,1") == 0); // sees someone, attacks: running
    PURR_CHECK(strcmp(tick(0), "1") == 0);
    PURR_CHECK(strcmp(tick(0), "1") == 0);
    w.Script.answers.at[ATTACK] = FAILURE; // the attack fails: the selector falls through to the patrol
    PURR_CHECK(strcmp(tick(0), "1,2") == 0);
}

PURR_TEST(behaviortrees_repeat_runs_its_child_once_a_tick_then_succeeds)
{
    start(FAILURE, SUCCESS, SUCCESS, SUCCESS, SUCCESS);
    PURR_CHECK(strcmp(first(1), "3") == 0);
    PURR_CHECK(strcmp(tick(1), "3") == 0);
    PURR_CHECK(strcmp(tick(1), "3") == 0); // the third: Repeat 3 succeeded
    PURR_CHECK(w.Script.last.at[1] == BehaviorTrees_Status_Success);
    PURR_CHECK(strcmp(tick(1), "3") == 0); // the root again
    w.Script.answers.at[STEP] = FAILURE;
    PURR_CHECK(strcmp(tick(1), "3") == 0);
    PURR_CHECK(w.Script.last.at[1] == BehaviorTrees_Status_Failure); // a failing child fails the repeat at once
}

PURR_TEST(behaviortrees_a_cooldown_skips_its_child_and_an_inverter_turns_the_answer)
{
    start(FAILURE, SUCCESS, SUCCESS, SUCCESS, SUCCESS);
    PURR_CHECK(strcmp(first(2), "4") == 0);
    PURR_CHECK(w.Script.last.at[2] == BehaviorTrees_Status_Failure); // Rest succeeded; inverted
    for (int i = 0; i < 4; i++)
    {
        PURR_CHECK(strcmp(tick(2), "") == 0); // cooling down: Failure without running Rest, inverted
        PURR_CHECK(w.Script.last.at[2] == BehaviorTrees_Status_Success);
    }
    PURR_CHECK(strcmp(tick(2), "4") == 0); // five ticks later it runs again
}
