#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static char lines[8][64];
static int had;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)kind;
    (void)file;
    (void)line;
    if (had < 8) snprintf(lines[had++], sizeof lines[0], "%s", text);
}

PURR_TEST(a_types_own_names_come_before_those_outside_it)
{
    purr_debug_log_to(hear);
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    purr_debug_log_to(NULL);
    static const char *const all[] = {"15 7 8 22 2", "6 7 934 7 8"};
    const int count = (int)(sizeof all / sizeof all[0]);
    for (int i = 0; i < had || i < count; i++) {
        const char *is = i < had ? lines[i] : "", *wants = i < count ? all[i] : "";
        if (strcmp(is, wants) != 0) printf("  line %d says '%s', not '%s'\n", i, is, wants);
        PURR_CHECK(strcmp(is, wants) == 0);
    }
    PURR_CHECK(local.Heard.ran == 8);
    purr_local_free(&local);
    purr_world_free(&world);
}
