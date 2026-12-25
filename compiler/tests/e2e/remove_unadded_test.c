// A Remove of a component no entity can have (remove_unadded.purr) compiles, and does nothing. Two units are made
// in the first tick, one of them with `Given`; each tick each counts itself, asks for the two components nothing
// gives (never there: 100 would be added) and for `Given` (there for the one made with it: 1 a tick), and has the
// two taken off.

#include <stdint.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(remove_of_a_component_nothing_has_does_nothing)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int tick = 1; tick <= 3; tick++) {
        purr_world_tick(&world);
        int units = 0, given = 0;
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (!purr_has_Unit(&world, e)) continue;
            units++;
            const bool has = purr_has_Given(&world, e);
            given += has;
            PURR_CHECK(purr_get_Unit(&world, e).ticks == tick);
            PURR_CHECK(purr_get_Unit(&world, e).asked == (has ? tick : 0));
            PURR_CHECK(!purr_has_Never(&world, e) && !purr_has_NeverKept(&world, e));
        }
        PURR_CHECK(units == 2 && given == 1);
    }
    purr_world_free(&world);
}
