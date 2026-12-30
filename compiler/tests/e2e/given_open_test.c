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

PURR_TEST(a_generics_calls_mean_what_they_do_in_each_instantiation)
{
    purr_debug_log_to(hear);
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    purr_debug_log_to(NULL);
    static const char *const all[] = {"78 78 3 any 2.53", "78 0 any w3", "23 15", "1 3 1 4, 2 0.5 2 0.5", "3005 103105 ints", "205 15 101"};
    const int count = (int)(sizeof all / sizeof all[0]);
    for (int i = 0; i < had || i < count; i++) {
        const char *is = i < had ? lines[i] : "", *wants = i < count ? all[i] : "";
        if (strcmp(is, wants) != 0) printf("  line %d says '%s', not '%s'\n", i, is, wants);
        PURR_CHECK(strcmp(is, wants) == 0);
    }
}
