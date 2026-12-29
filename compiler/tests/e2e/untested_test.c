// A front end's game whose code uses references its developer didn't test (untested_hosts/game.purr, with the map
// untested_map.cmake writes): each such use says its message once, at the developer's line, however many ticks and
// Seekers miss it, and not one that was tested says anything. The messages and lines are those untested_hosts/godot.txt
// has. Built as a release too (PURR_UNTESTED_STRIPPED), a Unity game: what is said then has no names, and is said
// once a use of a class's.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"
#include "untested_said.h" // static const struct { int line; const char *text; } untested_said[]

enum { said_room = 64, uses = sizeof untested_said / sizeof *untested_said };

static purr_world world;
static int said_count;
static char said_text[said_room][640];
static char said_file[said_room][128];
static int said_line[said_room];

static void hear(const int kind, const char *text, const char *file, const int line)
{
    if (kind != PURR_DEBUG_ERROR) return; // Seeker_Waits' own
    if (said_count < said_room) {
        snprintf(said_text[said_count], sizeof said_text[0], "%s", text);
        snprintf(said_file[said_count], sizeof said_file[0], "%s", file ? file : "");
        said_line[said_count] = line;
    }
    said_count++;
}

PURR_TEST(each_untested_use_is_said_once_and_no_tested_one)
{
    purr_debug_log_to(hear);
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 12; i++) purr_world_tick(&world);
#ifdef PURR_UNTESTED_STRIPPED
    for (int i = 0; i < said_count && i < said_room; i++) {
        PURR_CHECK(!said_file[i][0] && !said_line[i]);
        PURR_CHECK(strstr(said_text[i], "had none of the component it used (site ") != NULL);
        for (int k = 0; k < i; k++) PURR_CHECK(strcmp(said_text[i], said_text[k]) != 0);
    }
    // (Not a Transform's, nor a helper's, nor a change of what an object is or where it hangs, which a release never said)
    PURR_CHECK(said_count > uses / 3 && said_count < uses * 2 / 3);
#else
    for (int k = 0; k < uses; k++) {
        int times = 0;
        for (int i = 0; i < said_count && i < said_room; i++) {
            times += said_line[i] == untested_said[k].line && strcmp(said_text[i], untested_said[k].text) == 0;
        }
        if (times != 1) printf("%d: said %d times: %s\n", untested_said[k].line, times, untested_said[k].text);
        PURR_CHECK(times == 1);
    }
    for (int i = 0; i < said_count && i < said_room; i++) {
        bool known = strcmp(said_file[i], "C:/Yard/seeker.gd") == 0;
        for (int k = 0, found = 0; k <= uses && known && !found; k++) {
            if (k == uses) known = false;
            else found = said_line[i] == untested_said[k].line && strcmp(said_text[i], untested_said[k].text) == 0;
        }
        if (!known) printf("%s:%d: %s\n", said_file[i], said_line[i], said_text[i]);
        PURR_CHECK(known);
    }
    PURR_CHECK(said_count == uses);
#endif
    purr_world_free(&world);
    purr_debug_log_to(NULL);
}
