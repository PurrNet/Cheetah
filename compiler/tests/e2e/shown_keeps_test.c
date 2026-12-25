#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// The game of compiler/csharp/tests/identity-shown-keeps, lowered from C#: simulated classes whose Views make the
// simulation keep something. A Marker's one use of its Transform is a View handed where it stands, so its entities
// keep a Transform with the View and none without; a Fuse's task sends two Views and keeps a count for each in its
// frame; a Flare's coroutine, and the method it invokes, keep the entity the made event names and their counts while
// they wait. A View never changes what the simulation computes, and it may make it keep what the View is handed,
// which a waiting task does for as long as it waits.
//
// Built twice: as it lowers (SHOWN_LINES) and from the same C# with every View deleted. Each prints, after
// every tick, its entities (how many, and their identities), and every field the game's code reads as a view sees it
// (shown_keeps_seen.purr), and purrc_shown_keeps_same holds the two against each other. Each prints its world's hash
// on a line of its own, which the test reads to see that the two worlds are not the same world: this is the case
// the hash can't speak for.

#define TICKS 120u

static purr_views views;

// How many entities, and which: their identities in a sum, whatever slots and tables they are kept in
static uint32_t alive(const purr_world *w, uint64_t *which)
{
    uint32_t count = 0;
    *which = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_is_null(e)) continue;
        count++;
        *which += (e.birth * 0x9E3779B97F4A7C15ull) ^ (e.lineage * 0xC2B2AE3D27D4EB4Full) ^ (e.lineage >> 29);
    }
    return count;
}

PURR_TEST(shown_keeps_ticks)
{
    static purr_world world;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    uint32_t most = 0, least = UINT32_MAX, both = 0;
    for (uint32_t tick = 0; tick < TICKS; tick++) {
        purr_world_tick_events(&world, NULL, &events);
        purr_local_events(&local, &events);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        uint64_t which;
        const uint32_t entities = alive(&world, &which);
        if (entities > most) most = entities;
        if (entities < least) least = entities;
        const KeepsSeen *seen = &local.KeepsSeen;
        printf("shownkeeps %u entities %u %016" PRIx64 " markers %d hits %d %d strikes %d %d fuses %d burns %d %d lengths %.9g %.9g flares %d flashes %d %d heats %.9g %.9g\n",
               tick, entities, which, seen->markers, seen->hits, seen->hitsSquared, seen->strikes, seen->strikesSquared, seen->fuses, seen->burns,
               seen->burnsSquared, (double)seen->lengths, (double)seen->lengthsSquared, seen->flares, seen->flashes, seen->flashesSquared, (double)seen->heats,
               (double)seen->heatsSquared);
        printf("shownhash %u %016" PRIx64 "\n", tick, purr_world_hash(&world));
        if (tick == 0u) {
            // What the game starts with, as the view reads it: three markers of 0, 3 and 40 hits, two fuses of 3 and 2
            PURR_CHECK(entities >= 5u && seen->markers == 3 && seen->hits == 43 && seen->hitsSquared == 1609);
            PURR_CHECK(seen->fuses == 2 && seen->lengths == 5.0f && seen->lengthsSquared == 13.0f);
            // ...and two flares of heat 1 and 2, lit by nothing yet
            PURR_CHECK(entities >= 7u && seen->flares == 2 && seen->flashes == 0 && seen->heats == 3.0f && seen->heatsSquared == 5.0f);
        }
        // A flare's coroutine is waiting with its first flash made and no heat gained (lit in tick 3, on at the end of
        // tick 9), and then a second one of the same flare beside it (lit again in tick 14, the first on in tick 15)
        if (tick == 6u) PURR_CHECK(seen->flares == 2 && seen->flashes == 2 && seen->heats == 3.0f);
        if (tick == 14u) PURR_CHECK(seen->flares == 2 && seen->flashes == 6 && seen->heats == 4.0f);
        if (seen->flares == 2) both = tick;
    }
    // The markers are destroyed at their seventh strike, the fuses when nothing is left of them and the flares by the
    // method their coroutines invoke, while later coroutines of theirs wait: every entity the scene made goes, at a
    // tick the game's own values decide
    PURR_CHECK(most >= 7u && least < most);
    PURR_CHECK(local.KeepsSeen.markers == 0 && local.KeepsSeen.fuses == 0 && local.KeepsSeen.flares == 0);
    PURR_CHECK(both >= 14u && both < TICKS - 1u);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}
