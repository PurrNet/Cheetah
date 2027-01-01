#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_local local;
static purr_views views;

// `pack`: what the machine keeps goes through bytes after each frame, as for a new build of the game
static void play(const bool pack)
{
    static purr_world w;
    static purr_local again;
    purr_local_init(&local);
    purr_world_init(&w, 1.0f);
    for (int t = 1; t <= 12; t++) {
        purr_world_tick(&w);
        purr_frame(&w, NULL, 1, &w, NULL, 1, &local, &views);
        // One is made every third tick, and lives as long: then the match has it no more
        const int made = (t - 1) / 3 * 3 + 1;
        PURR_CHECK(local.State_local.sum == made + 100 * (t - made));
        const int first = t > 2 ? t - 2 : 1;
        int owns = t > 1 ? 2 : 1;
        for (int i = first; i <= t; i++) owns += i + 1000;
        PURR_CHECK(local.State_local.owns == owns);
        // Its own objects go with the places that had them: the last three are there, with a next each
        PURR_CHECK(local.purr_stores[0].live_count == 2u * (uint32_t)(t - first + 1));
        if (!pack) continue;
        const uint32_t size = purr_local_pack(&local, NULL, 0);
        uint8_t *bytes = malloc(size);
        PURR_REQUIRE(bytes);
        PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
        PURR_REQUIRE(purr_local_unpack(&again, bytes, size));
        free(bytes);
        purr_local_free(&local);
        local = again;
        memset(&again, 0, sizeof again);
        purr_local_lent(&local, &w, &w);
    }
    purr_local_free(&local);
    purr_world_free(&w);
}

PURR_TEST(objects_local_heap) { play(false); }

PURR_TEST(objects_local_heap_packed) { play(true); }

// The tick two are made in is played again, and makes them the other way round: each has the other's number then
PURR_TEST(objects_local_turned)
{
    static purr_world w, start;
    purr_local_init(&local);
    purr_world_init(&start, 1.0f);
    for (int i = 0; i < 4; i++) {
        purr_world_copy(&w, &start);
        w.State.turned = i % 2 == 1;
        purr_world_tick(&w);
        purr_frame(&w, NULL, 1, &w, NULL, 1, &local, &views);
        PURR_CHECK(local.State_local.both == 12 && local.State_local.same);
    }
    purr_local_free(&local);
    purr_world_free(&w);
    purr_world_free(&start);
}
