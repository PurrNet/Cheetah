// A build of consensus_rooms.purr as purr writes one for an editor's embed to load (compiler/cli/build.c's library.c).
// The program that loads it (consensus_rooms.c) isn't linked to it: what the view sees and is told goes through the
// environment of the process both are in.

#ifndef _WIN32
#define _DEFAULT_SOURCE // setenv under strict C
#endif

#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/run.h"

extern const purr_layout purr_game_layout;

static void say(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

void Seen(const int ticks, const int players, const int held, const int bumps, const int level, const int began, const int placer)
{
    char text[96];
    snprintf(text, sizeof text, "%d %d %d %d %d %d %d", ticks, players, held, bumps, level, began, placer);
    say("PURR_TEST_SEEN", text);
}

void There(const int region)
{
    (void)region;
}

int Bumping(void)
{
    const char *asked = getenv("PURR_TEST_BUMP");
    if (!asked || asked[0] != '1') return 0;
    say("PURR_TEST_BUMP", "0");
    return 1;
}

PURR_HOST_EXPORT const purr_host_game *purr_host_library(void)
{
    static purr_host_game game;
    game = purr_host_game_api;
    game.layout = &purr_game_layout;
    return &game;
}

PURR_HOST_EXPORT uint64_t purr_host_library_shape(void)
{
    return PURR_HOST_SHAPE;
}

PURR_HOST_EXPORT const char *purr_host_library_made_by(void)
{
    return "test";
}
