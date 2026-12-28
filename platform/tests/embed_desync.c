// The desync check (purr_embed_desync_check): platform/tests/embed_desync.purr, whose Leak is C that
// counts up while `leaking`, which the world doesn't hold. Run again, a tick that called it comes out otherwise.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/run.h"
#include "purr_test.h"

static bool leaking; // Counts up at each call
static bool once;    // ...or 7 at the next call alone
static int32_t leaks;

int32_t Leak(void)
{
    if (once) {
        once = false;
        return 7;
    }
    return leaking ? ++leaks : 0;
}

static char program[] = "embed_desync";

static void frames(purr_embed *e, const int count)
{
    for (int i = 0; i < count; i++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
}

// What the log has, its problems' text, one after another into `out`: how many problems
static int problems(char *out, const size_t capacity)
{
    int count = 0;
    size_t used = 0;
    out[0] = '\0';
    for (purr_embed_said line; purr_embed_log_next(NULL, &line);) {
        if (line.kind != PURR_EMBED_LOG_PROBLEM) continue;
        count++;
        const int n = snprintf(out + used, capacity - used, "%s\n", line.text);
        if (n > 0) used = used + (size_t)n < capacity ? used + (size_t)n : capacity - 1u;
    }
    return count;
}

PURR_TEST(desync_check_finds_the_tick_and_the_field)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    static char said[16384];
    frames(e, 30);
    (void)problems(said, sizeof said); // What starting said

    // A match that reads nothing else: nothing found, the check on or off
    purr_embed_desync_check(e, true);
    frames(e, 120);
    PURR_CHECK(problems(said, sizeof said) == 0);

    // Leak gives 7 once, to the first entity's tick: that tick comes out otherwise when run again, its Drift.leaked
    // alone; and the check goes on from the match's world, so the ticks after it are the same again
    once = true;
    frames(e, 120);
    int found = problems(said, sizeof said);
    printf("%s", said);
    PURR_CHECK(found == 1);
    PURR_CHECK(strstr(said, "gave a different result when run again") != NULL);
    PURR_CHECK(strstr(said, "Drift.leaked of entity") != NULL);
    // Whichever ran the tick first got the 7: the run again, at a frame's start, or the match's own tick
    PURR_CHECK(strstr(said, ": 0 (run again) vs 7 (played)") != NULL || strstr(said, ": 7 (run again) vs 0 (played)") != NULL);
    PURR_CHECK(strstr(said, "Drift.steady") == NULL); // What came out the same isn't said
    PURR_CHECK(strstr(said, "Drift.speed") == NULL);
    PURR_CHECK(strstr(said, "Drift.label") == NULL);

    // A game that leaks every tick says it three times, the last that no more are said
    leaking = true;
    frames(e, 60);
    leaking = false;
    found = problems(said, sizeof said);
    PURR_CHECK(found == 2); // The third of three
    PURR_CHECK(strstr(said, "Turn the check off and on to see more ticks") != NULL);
    frames(e, 30);
    PURR_CHECK(problems(said, sizeof said) == 0);

    // Off, nothing is run again; on again, it says ticks again
    purr_embed_desync_check(e, false);
    leaking = true;
    frames(e, 10);
    leaking = false;
    frames(e, 30);
    PURR_CHECK(problems(said, sizeof said) == 0);
    purr_embed_desync_check(e, true);
    frames(e, 30);
    once = true;
    frames(e, 60);
    PURR_CHECK(problems(said, sizeof said) == 1);
    purr_embed_destroy(e);
}
