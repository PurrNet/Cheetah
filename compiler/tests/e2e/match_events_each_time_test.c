#include "game.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static purr_world world;

static void begin(const int32_t count)
{
    purr_world_init(&world, 1.0f / 60.0f);
    world.Log.count = count;
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
}

// Every post's `rung`, in the entities' order, as one number
static uint32_t rung(void)
{
    uint32_t h = 0, count = 0;
    const purr_entity *const all = purr_entities_ordered(&world.entities, &count);
    for (uint32_t i = 0; i < count; i++) {
        if (purr_has_Post(&world, all[i])) h = h * 31u + (uint32_t)purr_get_Post(&world, all[i]).rung;
    }
    return h;
}

PURR_TEST(match_events_each_does_what_the_loop_by_hand_does)
{
    uint32_t wrote[2];
    int32_t read[2];
    for (int by_hand = 0; by_hand < 2; by_hand++) {
        begin(40);
        world.Log.turn = by_hand ? 3 : 1;
        purr_world_tick(&world);
        purr_world_tick(&world);
        wrote[by_hand] = rung();
        world.Log.turn = by_hand ? 4 : 2;
        purr_world_tick(&world);
        read[by_hand] = world.Log.read;
        purr_world_free(&world);
    }
    PURR_CHECK(wrote[0] == wrote[1] && wrote[0] != 0u);
    PURR_CHECK(read[0] == read[1] && read[0] == 39 * 40 / 2);
}

// What an event a tick takes with so many entities to hear it: PURR_EACH_TIME=10000, the release build
PURR_TEST(match_events_each_is_timed_when_asked)
{
    const char *asked = getenv("PURR_EACH_TIME");
    const int32_t count = asked ? atoi(asked) : 0;
    if (count <= 0) return;
    static const char *const names[] = {"no event", "[Each], changes", "[Each], reads", "by hand, changes", "by hand, reads"};
    begin(count);
    double least[5] = {1e18, 1e18, 1e18, 1e18, 1e18};
    for (int run = 0; run < 60; run++) {
        for (int turn = 0; turn < 5; turn++) {
            world.Log.turn = turn;
            purr_world_tick(&world);
            struct timespec from, to;
            timespec_get(&from, TIME_UTC);
            for (int tick = 0; tick < 10; tick++) purr_world_tick(&world);
            timespec_get(&to, TIME_UTC);
            const double took = ((double)(to.tv_sec - from.tv_sec) * 1e9 + (double)(to.tv_nsec - from.tv_nsec)) / 10.0;
            if (took < least[turn]) least[turn] = took;
        }
    }
    for (int turn = 0; turn < 5; turn++) printf("    %s: %.1f us a tick\n", names[turn], least[turn] / 1000.0);
    purr_world_free(&world);
}
