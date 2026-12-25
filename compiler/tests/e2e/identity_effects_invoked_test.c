// An effect made by a method `Invoke` runs later, as the C# front end lowers it (compiler/csharp/tests/
// identity-effects-invoked, whose expected Purr this game is; identity_effects_invoked_heard.purr hears it), as the
// corpus's Racing/ExplosiveBarrel.cs makes its explosion: the method is the simulation's code as its caller's is, so
// its `Instantiate` is an effect, in a View heard once, and no entity.
//
// The scene's Setup spawns a Mine, which steps one right a tick and on its second asks for its Blow in 0.1 s: 3 ticks
// at 30 a second, the nearest whole number. The Blow is heard once, in the fifth tick, handed where the Mine is then
// (5 steps right) and its one blast; the Mine is gone with it, and nothing else is made.
#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_event_log events;

static purr_entity MINE;

// A tick, with what this machine hears of it: the Views its local handler counts
static void tick(void)
{
    purr_world_tick_events(&world, NULL, &events);
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

static int alive(const purr_world *w)
{
    int count = 0;
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++)
        count += purr_entity_slot_of(&w->entities, i)->state == PURR_ENTITY_ALIVE;
    return count;
}

PURR_TEST(identity_effects_invoked_blow_is_heard_once_as_invoke_runs_it)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    events = (purr_event_log){0};
    MINE = purr_entity_in_slot(&world.entities, 1);
    PURR_REQUIRE(purr_has_Mine(&world, MINE));
    const int first = alive(&world); // The Main scene's and the Mine
    const BlastsHeard *heard = &local.BlastsHeard;
    for (int k = 1; k <= 8; k++) {
        tick();
        PURR_CHECK(heard->blasts == (k >= 5));
        PURR_CHECK(purr_has_Mine(&world, MINE) == (k < 5));
        PURR_CHECK(alive(&world) == first - (k >= 5));
        if (k < 5)
            PURR_CHECK(purr_get_Mine(&world, MINE).ticks == k && purr_get_Mine(&world, MINE).blasts == 0);
    }
    PURR_CHECK(heard->at.x == 5.0f && heard->at.y == 0.0f && heard->at.z == 0.0f);
    PURR_CHECK(purr_entity_equal(heard->by, MINE) && heard->handed == 1 && heard->others == 0);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}
