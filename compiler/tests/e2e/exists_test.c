// Whether an entity is there: compiler/tests/e2e/exists.purr, a tick at a time. 600 nests each spawn an egg every fourth
// tick and destroy it two ticks later, so in every tick some are laid, some are there and some are gone.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/list.h"
#include "purr_test.h"
#ifdef PURR_EXISTS_THREADS
#include "purr/platform.h"
#endif

#define NESTS 600
#define TICKS 24

static purr_entity nest_at(const purr_world *w, const int32_t i)
{
    const purr_entity *e = purr_list_read(&w->heap, w->Yard.nests, i, sizeof(purr_entity));
    return e ? *e : (purr_entity){0};
}

PURR_TEST(exists_says_what_is_there)
{
    static purr_world w;
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w); // Setup's nests are made at its end
    PURR_REQUIRE(purr_list_count(w.Yard.nests) == NESTS);
    int laid = 0, there = 0, gone = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        static Nest before[NESTS];
        static bool alive[NESTS];
        for (int32_t i = 0; i < NESTS; i++) {
            before[i] = purr_get_Nest(&w, nest_at(&w, i));
            alive[i] = purr_entity_alive(&w.entities, before[i].egg);
        }
        purr_world_tick(&w);
        for (int32_t i = 0; i < NESTS; i++) {
            const Nest now = purr_get_Nest(&w, nest_at(&w, i));
            // What a system sees is the world as the tick began: an egg destroyed in a tick is there until its end
            PURR_CHECK(now.there == alive[i]);
            PURR_CHECK(!now.lostThere);
            there += now.there;
            gone += !now.there && !purr_entity_is_null(before[i].egg);
            if (purr_entity_equal(now.egg, before[i].egg)) continue;
            // One it spawned was there at once, and stays unless the same tick destroyed it
            laid++;
            PURR_CHECK(now.fresh);
            PURR_CHECK(purr_entity_alive(&w.entities, now.egg) == (i % 50 != 0));
        }
        PURR_CHECK(!w.Yard.noneThere && w.Yard.bareThere);
    }
    PURR_CHECK(laid == NESTS * TICKS / 4 && there > 0 && gone > 0);
    PURR_CHECK(w.Yard.laid >= laid && w.Yard.heardFresh + w.Yard.broken == w.Yard.laid && w.Yard.heardGone == 0);
    PURR_CHECK(w.Yard.broken >= 12 * TICKS / 4);
    // The changes Warm made behind its test reached the eggs that were there
    int warm = 0;
    for (int32_t i = 0; i < NESTS; i++) {
        const purr_entity egg = purr_get_Nest(&w, nest_at(&w, i)).egg;
        warm += purr_has_Egg(&w, egg) && purr_get_Egg(&w, egg).warmth > 0;
    }
    PURR_CHECK(warm > 0);
    purr_world_free(&w);
}

// A copy, and a world from bytes, say the same of an egg spawned, or spawned and destroyed, at the clock they were
// taken at: the table's births go with it
PURR_TEST(exists_the_same_in_a_copy)
{
    static purr_world w, copy;
    purr_world_init(&w, 0.1f);
    for (int tick = 0; tick < 3; tick++) purr_world_tick(&w);
    purr_world_copy(&copy, &w);
    int alive = 0, dead = 0;
    for (int32_t i = 0; i < NESTS; i++) {
        const purr_entity egg = purr_get_Nest(&w, nest_at(&w, i)).egg;
        const bool there = purr_entity_exists(&w.entities, egg, w.purr_identity_clock);
        PURR_CHECK(there == purr_entity_alive(&w.entities, egg));
        PURR_CHECK(there == purr_entity_exists(&copy.entities, egg, copy.purr_identity_clock));
        alive += there;
        dead += !there && !purr_entity_is_null(egg);
    }
    PURR_CHECK(alive > 0 && dead > 0);
    purr_world_free(&copy);
    purr_world_free(&w);
}

PURR_TEST(exists_of_the_local_worlds_entities)
{
    static purr_world w;
    static purr_local local;
    static purr_views views;
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    purr_world_tick(&w);
    purr_local_init(&local);
    for (int frame = 0; frame < 2; frame++) purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Shed.ready && local.Shed.toolThere && !local.Shed.brokenThere && !local.Shed.noneThere && local.Shed.match);
    purr_local_free(&local);
    purr_world_free(&w);
}

#ifdef PURR_EXISTS_THREADS
// Lay's rows run apart and give the table their eggs once they are done, so the table can't say of an egg just
// spawned that it is there: what Exists says is the same as one thread's
PURR_TEST(exists_on_the_pool_is_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world one, many, kept;
    for (int attempt = 0; attempt < 4; attempt++) {
        purr_world_init(&one, 0.1f);
        purr_world_init(&many, 0.1f);
        for (int i = 0; i < TICKS; i++) {
            purr_world_copy(&kept, &many); // Its pages are shared every tick, as a session's are
            purr_world_tick(&one);
            purr_world_tick_on(&many, pool);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        }
        purr_world_free(&kept);
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif
