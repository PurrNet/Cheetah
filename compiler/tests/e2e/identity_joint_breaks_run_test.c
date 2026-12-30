// A joint's break in a game written in C# (compiler/csharp/tests/identity-joint-breaks, whose lowered Purr this is),
// run with the Box3D package: four boxes of a kilogram, each welded at its top to a static body, the weld's Break
// Force as the Inspector sets it (Box3D.Measured). A lamp's weld of 5 newtons breaks under its weight (10 newtons, the
// package's gravity) once the step's start has settled, and the lamp's `[On<Events.JointBroke>] void OnJointBroke(Events.JointBroke j)` hears it
// once, keeping the force the weld held, its length what Unity hands OnJointBreak (`currentForce`'s); the other lamp's
// weld of 100 holds, and it hears nothing. A sign hears its own, which reads nothing of it, and a chime its
// [On<T>, Local] OnJointBreak, Unity's name, at this machine's frames. A fifth box, a hook, keeps the FixedJoint it
// gives itself in a field, which is null from the tick it breaks in.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool same(const char *what, const int v, const int x)
{
    if (v == x) return true;
    printf("    %s is %d, not %d\n", what, v, x);
    return false;
}

static bool within(const char *what, const float v, const float low, const float high)
{
    if (v >= low && v <= high) return true;
    printf("    %s is %.7g, not between %g and %g\n", what, v, low, high);
    return false;
}

// The lamps, in the order they were spawned (the one of 5 newtons first), and the welds still there
static int lamps(Lamp out[2])
{
    int n = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Lamp(&world, e) && n < 2) out[n++] = purr_get_Lamp(&world, e);
    }
    return n;
}

static int welds(void)
{
    int n = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++)
        if (purr_has_Box3D_Joint(&world, purr_entity_in_slot(&world.entities, i))) n++;
    return n;
}

// The weld of 5 newtons breaks in the step after the 5 the start settles in:
// nothing is heard before it
PURR_TEST(identity_joint_breaks_run_heard_once)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Lamp l[2] = {0};
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    PURR_CHECK(same("lamps", lamps(l), 2));
    PURR_CHECK(same("the lamp's breaks after 5 ticks", l[0].broken, 0));
    PURR_CHECK(same("welds after 5 ticks", welds(), 5));
    for (int i = 0; i < 45; i++) purr_world_tick(&world);
    PURR_CHECK(same("lamps", lamps(l), 2));
    PURR_CHECK(same("the lamp's breaks", l[0].broken, 1));
    PURR_CHECK(within("the force the lamp was handed", l[0].force, 9.9f, 10.1f));
    PURR_CHECK(same("the steady lamp's breaks", l[1].broken, 0));
    // The steady lamp's weld alone is there
    PURR_CHECK(same("welds", welds(), 1));
    bool fallen = false;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Sign(&world, e)) fallen = purr_get_Sign(&world, e).fallen;
    }
    PURR_CHECK(fallen);
    purr_world_free(&world);
}

// A joint kept in a field, asked in each way C# has whether it is there: every one says so until it breaks, and none
// after. Three ways count the ticks it is there and three the ticks it isn't
PURR_TEST(identity_joint_breaks_run_kept)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int held = 0, hooks = 0;
    for (int t = 1; t <= 50; t++) {
        purr_world_tick(&world);
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (!purr_has_Hook(&world, e)) continue;
            const Hook h = purr_get_Hook(&world, e);
            hooks++;
            if (h.gone == 0) held = t;
            PURR_CHECK(same("the ways that say it's there", h.there, 5 * held));
            PURR_CHECK(same("the ways that say it's gone", h.gone, 5 * (t - held)));
        }
    }
    printf("    the hook's joint was there for %d ticks\n", held);
    PURR_CHECK(held >= 5 && held <= 10);
    PURR_CHECK(same("the ticks a hook was seen in", hooks, 50));
    purr_world_free(&world);
}

// The chime's OnJointBreak, marked [On<T>, Local]: heard at this machine's frames, from the events of the ticks before
// each, it rings once, in this machine's own state, handed the force as the match's handler is
PURR_TEST(identity_joint_breaks_run_local)
{
    static purr_local local;
    static purr_views views;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 50.0f);
    purr_local_init(&local);
    for (int i = 0; i < 50; i++) {
        purr_world_tick_events(&world, NULL, &events);
        if (i % 2 == 0) continue; // A frame each second tick
        purr_local_events(&local, &events);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    bool found = false;
    for (uint32_t i = 0; i < world.entities.next_unused && !found; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Chime(&world, e)) continue;
        found = true;
        PURR_CHECK(same("the chime's rings", purr_get_Chime_local(&local, e).rings, 1));
        PURR_CHECK(within("the chime's loudness", purr_get_Chime_local(&local, e).loudness, 9.9f, 10.1f));
    }
    PURR_CHECK(found);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}
