#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static purr_world world;
static char lines[8][64];
static int had;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)kind;
    (void)file;
    (void)line;
    if (had < 8) snprintf(lines[had++], sizeof lines[0], "%s", text);
}

PURR_TEST(a_call_means_the_function_csharp_picks)
{
    purr_debug_log_to(hear);
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    purr_debug_log_to(NULL);
    static const char *const all[] = {"1 1 2 1 1 2 12", "1 1 1 1 1 2 2", "2 1 1 1 1 1", "2 1 2 2 2 7", "1 2 2 1 1 2 1", "1 2 2 1 1", "11 22 11"};
    const int count = (int)(sizeof all / sizeof all[0]);
    for (int i = 0; i < had || i < count; i++) {
        const char *is = i < had ? lines[i] : "", *wants = i < count ? all[i] : "";
        if (strcmp(is, wants) != 0) printf("  line %d says '%s', not '%s'\n", i, is, wants);
        PURR_CHECK(strcmp(is, wants) == 0);
    }
}
