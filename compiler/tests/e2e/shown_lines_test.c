#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// The game of compiler/csharp/tests/identity-shown, lowered from C#: simulated classes whose Views reach Unity's
// objects and call plain C#, and which raise C# events. The lowering takes those lines out of the simulation
// and sends a made event where a View, or a raise that is played once, is passed.
//
// Built twice: as it lowers (SHOWN_LINES, with shown_lines_heard.purr, whose local handlers hear the made events),
// and from the same C# with every View and raise deleted. Each prints its world's hash after every tick, and
// purrc_shown_lines_same holds the two against each other: what only shows never changes the simulation.

#define TICKS 120u

static purr_views views;

static uint32_t alive(const purr_world *w)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) count += !purr_entity_is_null(purr_entity_in_slot(&w->entities, i));
    return count;
}

PURR_TEST(shown_lines_ticks)
{
    static purr_world world, quiet;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_init(&quiet, 1.0f / 30.0f);
    purr_local_init(&local);
    uint32_t most = 0;
    for (uint32_t tick = 0; tick < TICKS; tick++) {
#ifdef SHOWN_LINES
        const ShownHeard before = local.ShownHeard;
#endif
        const int32_t echoed = local.EchoHeard.echoed;
        // One world with a machine listening, one with none: a tick is the same in both
        purr_world_tick_events(&world, NULL, &events);
        purr_world_tick(&quiet);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&quiet));
        purr_local_events(&local, &events);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        const uint32_t entities = alive(&world);
        if (entities > most) most = entities;
        printf("shownlines %u hash %016" PRIx64 " entities %u\n", tick, purr_world_hash(&world), entities);
        if (tick == 5u) {
            // The tick the weakest Health dies in. Four Hits are handled: one each for the two others, and two for
            // it, the first of which has it destroyed. The game's own handler answers each with an Echoed sent to
            // the entity: four are sent and three are heard, one of the weakest's two finding it gone. An event
            // sent to an entity goes with the entity.
            PURR_CHECK(local.EchoHeard.echoed - echoed == 3);
#ifdef SHOWN_LINES
            // A made event is sent to the world with the entity among its values: all four are heard, the line
            // of the entity that is gone among them
            PURR_CHECK(local.ShownHeard.health - before.health == 4);
#endif
        }
    }
    // Entities came and went: the turrets' bullets, the weakest Health
    PURR_CHECK(most >= 10u && alive(&world) < most);
#ifdef SHOWN_LINES
    const ShownHeard *heard = &local.ShownHeard;
    printf("    made %d sure %d health %d jumps %d steps %d scores %d bullets %d\n", heard->made, heard->sure, heard->health, heard->jumps, heard->steps,
           heard->scores, heard->bullets);
    // A Hit every fifth tick: 24 for the Health that lives, 8 for the one of 30 and 4 for the one of 12
    PURR_CHECK(heard->made > 500 && heard->health == 24 + 8 + 4 && heard->bullets > 20);
    // With no server, a tick is sure when it is run: each is heard both ways
    PURR_CHECK(heard->sure > 0);
    // Two players jump every seventh tick from the second, handed the height the event held and the place the
    // simulation has the entity at: the first stands at (1, 2, 3), the second at the origin
    PURR_CHECK(heard->jumps == 2 * 17);
    PURR_CHECK(heard->places.x == 17.0f && heard->places.y == 34.0f && heard->places.z == 51.0f);
    float heights = 0;
    for (uint32_t tick = 1; tick < TICKS; tick += 7) heights += 2.0f * ((float)tick * 0.5f);
    PURR_CHECK(heard->heights == heights);
    // The loop's View is passed twice for each Steps, handed 0 and then 1
    PURR_CHECK(heard->steps == 2 * 2 * 11 && heard->stepped == 2 * 11);
    // An entity among the values: the one that scored, which the game sent as itself
    PURR_CHECK(heard->scores == 2 * 20 && heard->own == heard->scores);
    // Every type a made event carries, in one event of twenty-one values: the painter sends itself nine, and each
    // is heard with every part as it was sent
    printf("    paints %d painted %d dried %d left %d\n", heard->paints, heard->painted, heard->dried, heard->left);
    PURR_CHECK(heard->paints == 9 && heard->painted == 9);
    // A View after a `return` is played once each time it is passed, with the value as it was then: four of the
    // seven times the painter is told to dry it has two strokes to give, and what is left is 0, 1, 0 and 1
    PURR_CHECK(heard->dried == 4 && heard->left == 2);
#endif
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&quiet);
}
