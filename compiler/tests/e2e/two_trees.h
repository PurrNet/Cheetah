// Two behavior trees of one class, both run each tick, as each front end lowers them (compiler/csharp/tests/
// behavior-trees-two, godot/tests/lower/behavior_trees_two.gd, web/tests/lower/behavior-trees-two). `legs` waits 3 ticks
// and then steps, so it steps at every fourth run; `voice` shouts and rests 5 ticks, so it shouts at every fifth. Of
// different shapes, they'd start each other over at every run if they shared one place: no step ever, a shout each tick.
// The test that includes this names the fields as its language has them: STEPS, SHOUTS, STARTLED.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity sentry(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Sentry(&world, e)) return e;
    }
    return (purr_entity){0};
}

static Sentry s(void) { return purr_get_Sentry(&world, sentry()); }

// Ticks until it has run its trees once
static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4 && (!purr_has_Sentry(&world, sentry()) || s().SHOUTS == 0); i++) purr_world_tick(&world);
    PURR_CHECK(s().SHOUTS == 1 && s().STEPS == 0);
}

PURR_TEST(two_trees_of_one_class_each_go_on_from_their_own_place)
{
    start();
    for (int runs = 2; runs <= 60; runs++) {
        purr_world_tick(&world);
        PURR_CHECK(s().STEPS == runs / 4);
        PURR_CHECK(s().SHOUTS == (runs + 4) / 5);
    }
    purr_world_free(&world);
}

PURR_TEST(two_trees_a_reset_starts_one_over_and_leaves_the_other)
{
    start();
    purr_world_tick(&world);
    Sentry set = s();
    set.STARTLED = true;
    purr_set_Sentry(&world, sentry(), set);
    purr_world_tick(&world); // the third run: the legs would step at the next
    for (int runs = 4; runs <= 6; runs++) {
        purr_world_tick(&world);
        PURR_CHECK(s().STEPS == 0); // they wait their 3 ticks again
        PURR_CHECK(s().SHOUTS == (runs + 4) / 5); // the voice's rest wasn't touched
    }
    purr_world_tick(&world);
    PURR_CHECK(s().STEPS == 1);
    purr_world_free(&world);
}
