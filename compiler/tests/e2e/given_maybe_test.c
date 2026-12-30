#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static purr_world world;
static char lines[64][256];
static int had, said;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)file;
    (void)line;
    if (kind == PURR_DEBUG_ERROR) said += strstr(text, "it has no Unit") ? 1 : 100;
    else if (had < 64) snprintf(lines[had++], sizeof lines[0], "%s", text);
}

PURR_TEST(a_call_at_a_maybe_does_nothing_at_all_where_there_is_nobody)
{
    purr_debug_log_to(hear);
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
    purr_debug_log_to(NULL);
    static const char *const all[] = {
        "0 said 500 501 n 14",
        "0 told 471 hit 1 by 15, 455 hit 2 by 16 n 16",
        "0 two 438 40 n 18",
        "0 is 421 422 422 -1 n 2",
        "0 tells 422 told 435 n 13",
        "0 took 421",
        "0 sees 423",
        "0 rounds 2 sum 834 409 425 n 16",
        "0 keeps 1 1 'x2' 'x2' 's' n 2",
        "0 left 410 -1 e -1 n 2",
        "0 found 15",
        "0 got -1 407 392 n 16",
        "1 said 7 0 n 10",
        "1 told 3 mine 3 own, 4 fresh 0  n 10",
        "1 two 7 8 n 10",
        "1 is 0 0 -1 -1 n 0",
        "1 tells 4 fresh 0 n 10",
        "1 took none 0",
        "1 sees none 7",
        "1 rounds 0 sum -2 0 0 n 10",
        "1 keeps 0 7 '' '' '' n 0",
        "1 left 0 0  0 n 0",
        "1 found 0",
        "1 got 0 0 7 n 10",
        "2 said 7 0 n 10",
        "2 told 3 mine 3 own, 4 fresh 0  n 10",
        "2 two 7 8 n 10",
        "2 is 0 0 -1 -1 n 0",
        "2 tells 4 fresh 0 n 10",
        "2 took none 0",
        "2 sees none 7",
        "2 rounds 0 sum -2 0 0 n 10",
        "2 keeps 0 7 '' '' '' n 0",
        "2 left 0 0  0 n 0",
        "2 found 0",
        "2 got 0 0 7 n 10",
        "0 has 375 373 370 366 44 n 4",
        "0 either e -1",
        "1 has 0 0 0 0 0 n 0",
        "1 either  0",
        "row 1 7 0 n 0",
        "row 44 364 366 n 2",
        "handed true 363 false -1 362 -5",
    };
    const int count = (int)(sizeof all / sizeof all[0]);
    for (int i = 0; i < had || i < count; i++) {
        const char *is = i < had ? lines[i] : "", *wants = i < count ? all[i] : "";
        if (strcmp(is, wants) != 0) printf("  line %d says '%s', not '%s'\n", i, is, wants);
        PURR_CHECK(strcmp(is, wants) == 0);
    }
    PURR_CHECK(said == 1); // The Expected's, once
}
