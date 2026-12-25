// Expected(...) (expected.purr): each marked line that misses says its message once, as an error with its Purr
// file and line, however many turrets miss it and for however many ticks or frames; the unmarked read says nothing;
// and every value is what the unmarked calls give. Systems first, then this machine's views and local entities.
// Built with its names stripped too (PURR_EXPECTED_STRIPPED): each site then says a message of no names and no
// place, still once a site.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

static int said_count, said_wrong;
static const char *said_text[16];
static int said_line[16];

#ifdef PURR_EXPECTED_STRIPPED
enum { stripped = 1 };
#else
enum { stripped = 0 };
#endif

static void hear(const int kind, const char *text, const char *file, const int line)
{
    if (stripped) {
        if (kind != PURR_DEBUG_ERROR || file || line || !strstr(text, "had none of the component it used (site ")) said_wrong++;
        for (int i = 0; i < said_count && i < 16; i++) said_wrong += strcmp(said_text[i], text) == 0; // A site says once
    } else if (kind != PURR_DEBUG_ERROR || !file || !strstr(file, "expected.purr") || line <= 0) {
        said_wrong++;
    }
    if (said_count < 16) {
        said_text[said_count] = text;
        said_line[said_count] = line;
    }
    said_count++;
}

static bool said(const char *start, const int line)
{
    if (stripped) { // Its line is in its text, not its message: no name of the game's
        char tail[32];
        snprintf(tail, sizeof tail, ":%d)", line);
        for (int i = 0; i < said_count && i < 16; i++) {
            const size_t n = strlen(said_text[i]), t = strlen(tail);
            if (n >= t && strcmp(said_text[i] + n - t, tail) == 0) return true;
        }
        (void)start;
        return false;
    }
    for (int i = 0; i < said_count && i < 16; i++) {
        if (strncmp(said_text[i], start, strlen(start)) == 0) return said_line[i] == line;
    }
    return false;
}

PURR_TEST(expected_uses_say_each_miss_once_and_change_nothing)
{
    purr_debug_log_to(hear);
    purr_world_init(&world, 1.0f);
    const purr_entity target = purr_entity_in_slot(&world.entities, 1);
    const purr_entity named = purr_entity_in_slot(&world.entities, 2), none = purr_entity_in_slot(&world.entities, 3);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(said_count == 7);
    PURR_CHECK(said_wrong == 0);
    // The lines of expected.purr each is written on
    PURR_CHECK(said("read:", 35));
    PURR_CHECK(said("armor:", 36));
    PURR_CHECK(said("before:", 37));
    PURR_CHECK(said("hit:", 43));
    PURR_CHECK(said("mark:", 48));
    PURR_CHECK(said("aim:", 57));
    PURR_CHECK(said("armored:", 72)); // An entity that's there, and no Health
    // 1000 turrets add 1 a tick: the Edits that missed changed nothing, and nothing else misbehaved
    PURR_CHECK(purr_get_Health(&world, target).hp == 10 + 4 * 1000);
    PURR_CHECK(!purr_has_Mark(&world, target));
    const Turret a = purr_get_Turret(&world, named), b = purr_get_Turret(&world, none);
    PURR_CHECK(purr_get_Armor(&world, target).value == 3 + 4 * 1000);
    PURR_CHECK(a.read == 10 + 3 * 1000 && a.armor == 3 + 3 * 1000 && a.quiet == a.read && a.before == 10 + 3 * 1000);
    PURR_CHECK(b.read == 0 && b.armor == 0 && b.before == 0 && b.quiet == 0);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) { // The plate's Armor isn't read through a Health
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Guard(&world, e)) PURR_CHECK(purr_get_Guard(&world, e).armor == 0);
    }
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(said_count == 7); // Once a site, not once a tick
    // This machine's: a view's read of the match, a local entity's component read and set, said once a site over
    // frames, whatever the match's lines said before
    purr_local_init(&local);
    for (int i = 0; i < 6; i++) purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(said_count == 10);
    PURR_CHECK(said_wrong == 0);
    PURR_CHECK(said("watch:", 82));
    PURR_CHECK(said("glow:", 87));
    PURR_CHECK(said("lamp:", 88));
    PURR_CHECK(local.Watched.glow == 0 && purr_local_entity_count(&local) == 0);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_debug_log_to(NULL);
}
