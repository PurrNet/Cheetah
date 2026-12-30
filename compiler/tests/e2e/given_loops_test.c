#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static purr_world world;
static char lines[16][64];
static int had;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)kind;
    (void)file;
    (void)line;
    if (had < 16) snprintf(lines[had++], sizeof lines[0], "%s", text);
}

PURR_TEST(each_round_of_a_loop_makes_its_own)
{
    purr_debug_log_to(hear);
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 8; i++) purr_world_tick(&world);
    purr_debug_log_to(NULL);
    static const char *const all[] = {
        "at 100 0 102", "maybe 0 102", "sees 100 0 102", "fails 100 0 102", "any 'g0' '' 'g2'", "hits 100.2'w0' 0.0'' 100.2'w2'",
        "passed 2 102 0 0 6 106", "nested 200 0 0 101 202 203", "inside 100 0 102", "waits 100.2 0.0 100.2",
    };
    const int count = (int)(sizeof all / sizeof all[0]);
    for (int i = 0; i < had || i < count; i++) {
        const char *is = i < had ? lines[i] : "", *wants = i < count ? all[i] : "";
        if (strcmp(is, wants) != 0) printf("  line %d says '%s', not '%s'\n", i, is, wants);
        PURR_CHECK(strcmp(is, wants) == 0);
    }
}
