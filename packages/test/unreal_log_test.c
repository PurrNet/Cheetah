// A match of simulated Unreal C++ (a folder of compiler/unreal/tests, as the Purr it becomes) says what its expected.log
// says it does, line by line. purr_unreal_lower plays every folder so where a purr is installed; the few built here are
// played with no purr there, too: those whose bodies are attached to something and let go of.

#include <stdio.h>
#include <string.h>

#include UNREAL_GAME
#include "purr_test.h"

enum { TICKS = 130, LINE = 1024 };

static FILE *wanted;
static int count, wrong;

// The next line of the log, without its end. False at the last one's
static bool next(char *line)
{
    if (!fgets(line, LINE, wanted)) return false;
    line[strcspn(line, "\r\n")] = 0;
    return true;
}

static void heard(const int kind, const char *text, const char *file, const int line)
{
    (void)kind;
    (void)file;
    (void)line;
    char want[LINE] = "(nothing)";
    const bool more = next(want);
    count++;
    if (more && strcmp(want, text) == 0) return;
    if (wrong++ == 0) printf("  line %d\n  expected: %s\n  got:      %s\n", count, want, text);
}

PURR_TEST(unreal_scene_says_what_its_log_does)
{
    wanted = fopen(UNREAL_LOG, "rb");
    PURR_REQUIRE(wanted);
    purr_debug_log_to(heard);
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < TICKS; i++) purr_world_tick(&w);
    purr_debug_log_to(NULL);
    purr_world_free(&w);
    char left[LINE];
    const bool more = next(left);
    if (more) printf("  line %d\n  expected: %s\n  got:      (nothing)\n", count + 1, left);
    PURR_CHECK(!more && wrong == 0);
    fclose(wanted);
}
