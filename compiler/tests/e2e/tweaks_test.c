#include <string.h>

#include "game.h"
#include "purr_test.h"
#ifdef TWEAKS_LIVE
#include <stdio.h>

#include "purr/tweaks.h"
#endif

// tweaks/game.purr with its game.tweaks, built with dev (TWEAKS_LIVE) and without: both read the file's values,
// and a dev build reads the match's PurrTweaks and this machine's copy as they are now.

static purr_views views;

PURR_TEST(tweaks_read)
{
    static purr_world world;
    static purr_local local;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_world_tick(&world);
    const Seen *s = &world.Seen;
    PURR_CHECK(s->kick == 0.25f && s->rounds == 5 && s->auto_ && s->fast == 1 && s->unchanged == 2.0f);
    PURR_CHECK(s->fog.r == 0.5f && s->fog.a == 1.0f);
    PURR_CHECK(s->doubled == 0.5f && s->start == 5);
    const Fired *fired = &world.Fired; // Tweak fields
    PURR_CHECK(fired->kick == 0.3f && fired->kicked == 0.6f && fired->fast == 1);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Drawn.kick == 0.75f);
#ifdef TWEAKS_LIVE
    // What purrc worked out beside the C, which a running dev build takes as a .tweaks file changes: the build's values
    const purr_tweaks_api *api = purr_game_tweaks();
    PURR_REQUIRE(api != NULL && api->values[0]);
// A web build's sandbox has no files of this machine's (a page takes no tweaks as they change), and an Android
// test runs on a device, which has none of the build machine's either
#if !defined(__wasm__) && !defined(__ANDROID__)
    FILE *f = fopen(api->values, "rb");
    PURR_REQUIRE(f != NULL);
    static uint8_t bytes[1024];
    const size_t n = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    PurrTweakValues worked;
    PURR_CHECK(purr_tweaks_load(api, &worked, bytes, n) && memcmp(&worked, &world.PurrTweaks.values, sizeof worked) == 0);
#endif
    // Written plainly in game.tweaks, the menu can write over it; worked out there, or the code's, it leaves it
    for (uint32_t i = 0; i < api->count; i++) {
        const purr_tweak *t = &api->tweaks[i];
        if (strcmp(t->name, "KickUp") == 0) PURR_CHECK(t->plain && strstr(t->file, "tweaks/game.tweaks"));
        if (strcmp(t->name, "Rounds") == 0) PURR_CHECK(!t->plain);
        if (strcmp(t->name, "Gun.kick") == 0) PURR_CHECK(!t->plain && strcmp(t->type, "float") == 0);
        if (strcmp(t->name, "Gun.pace") == 0) PURR_CHECK(t->plain && strcmp(t->type, "Combat.Rate") == 0);
    }
    // Changed in the match, the match's code reads it; changed here, local code does
    world.PurrTweaks.values.KickUp = 1.0f;
    world.PurrTweaks.values.Combat_Speed = 0;
    world.PurrTweaks.values.Gun_kick = 1.5f;
    purr_world_tick(&world);
    PURR_CHECK(s->kick == 1.0f && s->doubled == 2.0f && s->fast == 0);
    PURR_CHECK(fired->kick == 1.5f && fired->kicked == 3.0f);
    local.PurrTweaksHere.values.KickUp = 2.0f;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Drawn.kick == 6.0f);
#endif
    purr_local_free(&local);
    purr_world_free(&world);
}
