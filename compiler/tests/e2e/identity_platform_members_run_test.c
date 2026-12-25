// Unity's PlatformEffector2D set from code, each member of it, in a game written in C#
// (compiler/csharp/tests/identity-platform-members, whose lowered Purr this is), run with the Box2D package: what each set
// makes of the Deck's OneWay and of its filter, what the members read after, and what its Collider Mask lets through.
// Every number below is worked out from Deck.cs and Rules.cs: 50 ticks a second, a pull of 10 meters a second each second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

#define DEGREES(d) ((float)(d) * 0.0174532925f)
#define EVERY INT64_C(0x1FFFFFFFF)
#define PLATFORM INT64_C(0x100000001) // Default's bit, and a Collider Mask's

static purr_world world;

typedef struct deck {
    Deck reads;
    Box2D_OneWay shape;
    Box2D_CollisionFilter filter;
} deck;

static deck after(int *tick, const int to)
{
    while (*tick < to) {
        purr_world_tick(&world);
        (*tick)++;
    }
    deck d = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Deck(&world, e)) continue;
        d.reads = purr_get_Deck(&world, e);
        d.shape = purr_get_Box2D_OneWay(&world, e);
        d.filter = purr_get_Box2D_CollisionFilter(&world, e);
    }
    return d;
}

static bool near(const float a, const float b)
{
    if (fabsf(a - b) < 1e-5f) return true;
    printf("    %.9g where %.9g is to be\n", a, b);
    return false;
}

// The height of the crate that fell from x
static float crate_height(const float x)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Crate(&world, e)) continue;
        const Box2D_Body body = purr_get_Box2D_Body(&world, e);
        if (fabsf(body.position.x - x) < 0.5f) return body.position.y;
    }
    return NAN;
}

PURR_TEST(identity_platform_members_run_each_member_set)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int tick = 0;
    // The arcs, a side's friction and the grouping, by the platform's number
    deck d = after(&tick, 1);
    PURR_CHECK(near(d.reads.surface, 90) && near(d.reads.side, 180) && d.reads.mask == -1 && d.reads.oneWay && d.reads.on);
    PURR_CHECK(near(d.shape.arc, DEGREES(90)) && near(d.shape.sideArc, DEGREES(180)));
    PURR_CHECK(d.shape.sideFriction && !d.shape.sideBounce && d.shape.group == 2);
    // Use One Way off: solid from everywhere, its sides as they were, and nothing to group
    d = after(&tick, 2);
    PURR_CHECK(near(d.reads.surface, 90) && !d.reads.oneWay && near(d.shape.arc, DEGREES(360)) && d.shape.group == 0);
    PURR_CHECK(d.shape.sideFriction && !d.shape.sideBounce);
    // The effector off: solid from everywhere, its sides too
    d = after(&tick, 3);
    PURR_CHECK(d.reads.oneWay && !d.reads.on && near(d.shape.arc, DEGREES(360)) && d.shape.group == 0);
    PURR_CHECK(d.shape.sideFriction && d.shape.sideBounce);
    // On again, and a Collider Mask without layer 3
    PURR_CHECK(d.filter.category == 1 && d.filter.mask == EVERY);
    d = after(&tick, 4);
    PURR_CHECK(d.reads.on && near(d.shape.arc, DEGREES(90)) && d.shape.group == 2 && d.reads.mask == ~8);
    PURR_CHECK(d.filter.category == PLATFORM && d.filter.mask == (EVERY & ~INT64_C(8)));
    // Use Collider Mask off: what its layer meets
    d = after(&tick, 5);
    PURR_CHECK(d.filter.category == 1 && d.filter.mask == EVERY);
    // ...and on, the mask set at the same time; an offset past a whole turn kept short of one
    d = after(&tick, 6);
    PURR_CHECK(d.reads.mask == ~24 && d.filter.category == PLATFORM && d.filter.mask == (EVERY & ~INT64_C(24)));
    PURR_CHECK(near(d.shape.angle, DEGREES(-359.9999)) && near(d.reads.surface, 45) && near(d.shape.arc, DEGREES(45)));
    // The crate on layer 3 falls through, one on layer 5 rests on the Deck; and so does a later one on layer 3, as the
    // mask has its bit back by then
    d = after(&tick, 200);
    PURR_CHECK(d.reads.mask == ~16 && d.filter.mask == (EVERY & ~INT64_C(16)));
    const float through = crate_height(-2), back = crate_height(0), held = crate_height(2);
    if (!(fabsf(through + 4.5f) < 0.02f && fabsf(back - 0.75f) < 0.02f && fabsf(held - 0.75f) < 0.02f))
        printf("    the crates rest at %.7g, %.7g and %.7g\n", through, back, held);
    PURR_CHECK(fabsf(through + 4.5f) < 0.02f && fabsf(back - 0.75f) < 0.02f && fabsf(held - 0.75f) < 0.02f);
    purr_world_free(&world);
}
