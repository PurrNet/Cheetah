// A child collider's script in a game written in C# whose class makes the collider a trigger and solid again
// (compiler/csharp/tests/identity-hits-switched, whose lowered Purr this is), run with the Box3D package, the glue
// unity.json adds such a game ("partsSwitchedSource") and what the bake writes on the part
// (e2e/identity_hits_switched_marks.purr): it hears a trigger's touches while it is one, and nothing while it is solid

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                                     \
    static bool find_##type(type *out)                                                 \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (!purr_has_##type(&world, e)) continue;                                 \
            *out = purr_get_##type(&world, e);                                         \
            return true;                                                               \
        }                                                                              \
        return false;                                                                  \
    }
FIND(Boot)
FIND(Hiker)
FIND(Ground)

static bool same(const char *what, const int at, const int v, const int x)
{
    if (v == x) return true;
    printf("    %s is %d at tick %d, not %d\n", what, v, at, x);
    return false;
}

// Solid until its 100th tick, through the Zone and onto the floor: the Boot hears neither, and the Hiker hears the Zone
// as each of its two colliders comes in and goes out. A trigger until its 150th: it hears the floor come in, once.
// Solid again: it hears the floor leave, once, and nothing more; and the floor's leaving names the Boot's collider, which
// was made again as it left
PURR_TEST(identity_hits_switched_run_hears_while_a_trigger)
{
    purr_world_init(&world, 1.0f / 50.0f);
    static const struct { int tick, triggers, exits, hiker_triggers, hiker_exits; } at[] = {
        {95, 0, 0, 2, 2}, {145, 1, 0, 3, 2}, {250, 1, 1, 3, 3}};
    int tick = 0;
    for (size_t i = 0; i < sizeof at / sizeof *at; i++) {
        for (; tick < at[i].tick; tick++) purr_world_tick(&world);
        Boot b = {0};
        Hiker h = {0};
        PURR_REQUIRE(find_Boot(&b));
        PURR_REQUIRE(find_Hiker(&h));
        PURR_CHECK(same("Boot.triggers", tick, b.triggers, at[i].triggers));
        PURR_CHECK(same("Boot.exits", tick, b.exits, at[i].exits));
        PURR_CHECK(same("Boot.collisions", tick, b.collisions, 0));
        PURR_CHECK(same("Hiker.triggers", tick, h.triggers, at[i].hiker_triggers));
        PURR_CHECK(same("Hiker.exits", tick, h.exits, at[i].hiker_exits));
    }
    Ground g = {0};
    PURR_REQUIRE(find_Ground(&g));
    PURR_CHECK(same("Ground.boots", tick, g.boots, 1));
    PURR_CHECK(same("Ground.left", tick, g.left, 1));
    purr_world_free(&world);
}
