#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;

// Main's Setup loads an arena and a lobby and spawns a counter of Main's own; the arena's spawns two counters and
// the lobby's one. Counters are found by enumerating private entity slots.
typedef struct counted {
    int arena, other;           // Counters by whether Born marked them
    int lobby_poked, arena_waited, wrong; // Poked's and Waited's counters, and any that ran for the wrong one
    bool arena_ok, other_ok;    // ...and whether each has what its scene's systems did
} counted;

static counted count_counters(const int ticks)
{
    counted c = {0, 0, 0, 0, 0, true, true};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Counter(&world, e)) continue;
        const Counter counter = purr_get_Counter(&world, e);
        if (counter.poked) c.lobby_poked++;
        if (counter.waited) c.arena_waited++;
        if ((counter.poked && counter.born) || (counter.waited && !counter.born)) c.wrong++;
        if (counter.born) {
            c.arena++;
            c.arena_ok &= counter.ticks == ticks && counter.outside == 0;
        } else {
            c.other++;
            c.other_ok &= counter.ticks == 0 && counter.outside == ticks;
        }
    }
    return c;
}

// Systems run for the entities their scene filters take: InArena for the arena's counters, NotArena for the others
// (Main's and the lobby's), EveryArena once a tick for each of the arena's entities (its own too); Born ran for the
// arena's counters alone.
PURR_TEST(scene_filters_systems_and_handlers)
{
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const counted c = count_counters(3);
    PURR_CHECK(c.arena == 2);
    PURR_CHECK(c.other == 2);
    PURR_CHECK(c.arena_ok);
    PURR_CHECK(c.other_ok);
    PURR_CHECK(world.Probe.everyArena == 3 * 3); // Its two counters, and the arena's own entity
    PURR_CHECK(c.lobby_poked == 1);  // Poked ran for the lobby's counter alone
    PURR_CHECK(c.arena_waited == 2); // Waited (async) for the arena's two
    PURR_CHECK(c.wrong == 0);
}

// Views too: ShowLobby sees the lobby's counter alone, ShowNotArena every counter no arena owns.
PURR_TEST(scene_filters_views)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    purr_views views = {0};
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.lobby == 1);    // Its counter's ticks (0), plus one
    PURR_CHECK(local.Seen.notArena == 2); // Main's counter and the lobby's
}
