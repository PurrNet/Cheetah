// A match of simulated Unreal C++ (a folder of compiler/unreal/tests, as the Purr it becomes) says what its expected.log
// says it does, line by line. purr_unreal_lower plays every folder so where a purr is installed; the few built here are
// played with no purr there, too: those whose bodies are attached to something and let go of, whose characters ride one, and
// whose bodies are damped.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include UNREAL_GAME
#include "purr_test.h"

// Of expected.log (packages/CMakeLists.txt)
static const char *const wanted[] = {
#include UNREAL_LOG
};

enum { TICKS = 130, LINE = 512, LINES = 512, WANTED = sizeof wanted / sizeof *wanted };

static char said[LINES][LINE];
static int said_count;

static void heard(const int kind, const char *text, const char *file, const int line)
{
    (void)kind;
    (void)file;
    (void)line;
    if (said_count < LINES) snprintf(said[said_count], LINE, "%s", text);
    said_count++;
}

// Whose lines begin with their Actor's number are held to each one's in order, as run.mjs holds them
static void by_actor(void)
{
    for (int i = 1; i < said_count; i++) {
        char line[LINE];
        memcpy(line, said[i], LINE);
        int at = i;
        for (; at > 0 && atoi(said[at - 1]) > atoi(line); at--) memcpy(said[at], said[at - 1], LINE);
        memcpy(said[at], line, LINE);
    }
}

PURR_TEST(unreal_scene_says_what_its_log_does)
{
    purr_debug_log_to(heard);
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < TICKS; i++) purr_world_tick(&w);
    purr_debug_log_to(NULL);
    purr_world_free(&w);
    PURR_REQUIRE(said_count <= LINES);
    if (UNREAL_BY_ACTOR) by_actor();
    for (int i = 0; i < said_count || i < WANTED; i++) {
        const char *want = i < WANTED ? wanted[i] : "(nothing)", *got = i < said_count ? said[i] : "(nothing)";
        if (strcmp(want, got) == 0) continue;
        printf("  line %d\n  expected: %s\n  got:      %s\n", i + 1, want, got);
        PURR_REQUIRE(false);
    }
}
