// Code of the game's that never comes to an end, in a development build (purr/endless.h): the program goes on, whichever
// engine it is, with an error that says where the code is, and the match is over. A match started after it plays.

#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/endless.h"
#include "purr/layout.h"
#include "purr/run.h"
#include "embed_told.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

static int ticks, steps, found, lost; // As the view last had them

void Told(const int of_ticks, const int of_steps, const int of_found, const int of_lost)
{
    ticks = of_ticks;
    steps = of_steps;
    found = of_found;
    lost = of_lost;
}

static void frames(purr_embed *e, const int count)
{
    for (int i = 0; i < count; i++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
}

static bool in_match(purr_embed *e)
{
    (void)told_players; // embed_told.h's, for other tests
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    return status.server;
}

// The errors of the game's code since the last asking: how many, and whether each says `part` and is in this game's file
// between the lines `from` and `to`, or in none for no line
static int errors(purr_embed *e, const char *part, const uint32_t from, const uint32_t to)
{
    static const char file[] = "embed_endless.purr";
    int count = 0;
    for (purr_embed_said line; purr_embed_log_next(e, &line);) {
        if (line.kind != PURR_EMBED_LOG_GAME_ERROR) continue;
        const size_t whole = strlen(line.file);
        const bool here = to ? whole >= sizeof file - 1u && strcmp(line.file + whole - (sizeof file - 1u), file) == 0 : !whole;
        PURR_CHECK(line.weight == PURR_EMBED_ERROR && here && line.line >= from && line.line <= to && strstr(line.text, part) != NULL);
        if (!(here && line.line >= from && line.line <= to && strstr(line.text, part))) fprintf(stderr, "%s:%u: %s\n", line.file, (unsigned)line.line, line.text);
        count++;
    }
    return count;
}

typedef struct endless {
    int32_t what;
    const char *says;
    uint32_t from, to; // Its lines in embed_endless.purr: the loop's, or those of the functions that call each other
    uint64_t after_ns, after_bytes;
} endless;

PURR_TEST(code_that_never_ends_ends_the_match_with_an_error)
{
    static char program[] = "embed";
    char *argv[] = {program};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 1, .argv = argv});
    PURR_REQUIRE(e != NULL);
    const uint64_t short_time = 200000000u, seconds = purr_endless_after_ns, much = purr_endless_after_bytes;
    PURR_CHECK(seconds == PURR_ENDLESS_SECONDS * 1000000000ull && much == PURR_ENDLESS_MEMORY);
    const endless all[] = {
        {1, "this loop went round for 10 seconds", 70u, 70u, short_time, much},
        {2, "this loop goes on and on, and what it makes took", 78u, 78u, seconds, 64u << 20},
        {3, "calling itself", 25u, 25u, short_time, much},
        {4, "calling itself", 32u, 37u, short_time, much},
        {5, "this loop went round for 10 seconds", 55u, 55u, short_time, much},
        {6, "this loop went round for 10 seconds", 45u, 45u, short_time, much},
        {8, "an endless chain of events: a spawn is 100000 deep in one tick", 0u, 0u, 6u * seconds, much}, // By how deep it is, on a slow machine too
        {9, "an endless chain of events: a spawn is ", 0u, 0u, short_time, much},
        {10, "an endless chain of events: Again is 100000 deep in one tick", 0u, 0u, 6u * seconds, much},
    };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        const endless one = all[i];
        PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0u) != 0u);
        frames(e, 20);
        PURR_REQUIRE(in_match(e) && ticks > 0);
        told(e);
        PURR_CHECK(errors(e, "", 0u, 0u) == 0);
        purr_endless_after_ns = one.after_ns;
        purr_endless_after_bytes = one.after_bytes;
        PURR_REQUIRE(purr_embed_command(e, purr_game_layout.type_count, 0, 0, &one.what, sizeof one.what));
        frames(e, 20);
        purr_endless_after_ns = seconds;
        purr_endless_after_bytes = much;
        PURR_CHECK(!in_match(e));
        const char *became = told(e);
        PURR_CHECK(strstr(became, "gone Failed: The match was stopped, as its code has a loop, a function or a chain of events that never ends.") != NULL);
        PURR_CHECK(errors(e, one.says, one.from, one.to) == 1);
    }

    // Long work that does end is left alone, and so are what calls itself 2,000 deep and a chain of 3,000 spawns
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0u) != 0u);
    frames(e, 20);
    const int before = ticks;
    const int32_t much_work = 7;
    PURR_REQUIRE(purr_embed_command(e, purr_game_layout.type_count, 0, 0, &much_work, sizeof much_work));
    frames(e, 20);
    PURR_CHECK(in_match(e) && ticks > before);
    PURR_CHECK(found >= 30000000 && steps == 2000 && lost == 200 + 200 * 500 + 3000);
    PURR_CHECK(errors(e, "", 0u, 0u) == 0);
    purr_embed_destroy(e);
}
