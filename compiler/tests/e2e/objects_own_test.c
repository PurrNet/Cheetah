#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static uint32_t own_objects(const purr_local *local)
{
    uint32_t n = 0;
    for (size_t i = 0; i < sizeof local->purr_stores / sizeof *local->purr_stores; i++) n += local->purr_stores[i].live_count;
    return n;
}

// What frame `at` of them all leaves, from 1, the first with no match: worked out by hand
static void check_frame(const purr_local *local, const int at)
{
    const Fx *fx = &local->Fx;
    PURR_CHECK(fx->looped == 8000 + at * 10 + at % 10); // The first of the list is the best and the map's too: 7, then one more
    PURR_CHECK(fx->rings == 123123);
    PURR_CHECK(fx->heard == at && fx->sum == 110); // The event's two are the list's first
    PURR_CHECK(fx->waits == 1 && fx->waited == (at < 3 ? 0 : 2211)); // The task's two names and the map's are one, across its waits
    PURR_CHECK(fx->offline == (at == 1 ? 16 : 16 + (at - 1) * 16 + (at - 1) * at / 2)); // The match's constant has one more each tick
    if (at == 1) return;
    PURR_CHECK(fx->steps == (15 + at) * 1001);
    PURR_CHECK(fx->trails == (at < 4 ? at - 1 : 3) * 100 + 59); // The one made is what the trail's last and `newest` are
    PURR_CHECK(fx->marks == ((at - 2) % 4 + 1) * 100 + (at - 2) / 4 * 4 + 1); // A component's two places, four frames long
}

PURR_TEST(objects_own)
{
    static purr_world world;
    static purr_local local, again;
    static purr_views views;
    purr_local_init(&local);
    purr_frame(NULL, NULL, 1, NULL, NULL, 1, &local, &views); // Before any match: the constants are there too
    check_frame(&local, 1);
    purr_world_init(&world, 1.0f);
    uint32_t most = 0;
    for (int at = 2; at < 600; at++) {
        purr_event_log events = {0};
        purr_world_tick_events(&world, NULL, &events);
        purr_local_events(&local, &events);
        purr_event_log_free(&events);
        const uint64_t hash = purr_world_hash(&world);
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
        PURR_CHECK(purr_world_hash(&world) == hash);
        check_frame(&local, at);
        const uint32_t live = own_objects(&local);
        if (live > most) most = live;
        if (at == 2 || at == 30) { // Packed as its task waits, and read back: it goes on the same
            const uint32_t size = purr_local_pack(&local, NULL, 0);
            uint8_t *bytes = malloc(size);
            PURR_REQUIRE(bytes);
            PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
            PURR_REQUIRE(purr_local_unpack(&again, bytes, size));
            PURR_CHECK(own_objects(&again) == live);
            free(bytes);
            purr_local_free(&local);
            local = again;
            memset(&again, 0, sizeof again);
        }
    }
    PURR_CHECK(most < 300); // What nothing has goes, a ring too
    purr_local_free(&local);
    purr_world_free(&world);
}
