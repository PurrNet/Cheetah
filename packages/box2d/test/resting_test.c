// Casts from where a body rests, as real Unity 6000.0.85f2 answered of the same scene (Collider2D.Cast, Rigidbody2D.Cast,
// Physics2D.BoxCastAll and BoxCast) and real Godot 4.7.2 its own (test_move): along the floor it rests on, or away from
// it, a shape meets only the wall ahead, neither the floor nor the next box of it as a wall; down, the floor at once

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "purr_test.h"
#include "resting.h"

enum { RIGHT, LEFT, UP, DOWN, OFF, INTO, WAYS };
enum { ITS_COLLIDER, ITS_BODY, ALL, FIRST, SWEPT, KINDS };

static purr_world world;

static bool row(const int who, const int asked, const int way, const int order, Row *found)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Row(&world, e)) continue;
        *found = purr_get_Row(&world, e);
        if (found->who == who && found->asked == asked && found->way == way && found->order == order) return true;
    }
    memset(found, 0, sizeof *found);
    return false;
}

// One hit, `d` away, its normal (x, y)
static void only(const int who, const int asked, const int way, const float d, const float x, const float y)
{
    Row first, second;
    const bool one = row(who, asked, way, 0, &first), more = row(who, asked, way, 1, &second);
    const bool right = one && !more && fabsf(first.d - d) < 0.011f && fabsf(first.n.x - x) < 0.01f && fabsf(first.n.y - y) < 0.01f;
    if (!right)
        printf("    who %d asked %d way %d: %s %.4f (%.2f %.2f)%s, not %.4f (%.2f %.2f)\n", who, asked, way, one ? "met" : "none", (double)first.d,
               (double)first.n.x, (double)first.n.y, more ? " and more" : "", (double)d, (double)x, (double)y);
    PURR_CHECK(right);
}

static void none(const int who, const int asked, const int way)
{
    Row first;
    const bool met = row(who, asked, way, 0, &first);
    if (met) printf("    who %d asked %d way %d: met %.4f (%.2f %.2f), not none\n", who, asked, way, (double)first.d, (double)first.n.x, (double)first.n.y);
    PURR_CHECK(!met);
}

PURR_TEST(box2d_a_cast_passes_by_what_its_shape_only_rests_on)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 105; i++) purr_world_tick(&world);
    for (int asked = 0; asked < KINDS; asked++) {
        for (int who = 0; who <= 2; who++) {
            only(who, asked, RIGHT, 4.5f, -1, 0);
            only(who, asked, OFF, 4.5f, -1, 0);
            none(who, asked, LEFT);
            none(who, asked, UP);
            // A sweep leaves out what it starts in, which a ball doesn't: its cast stops within a slop of the floor
            if (asked == SWEPT && who == 0) none(who, asked, DOWN);
            else only(who, asked, DOWN, 0, 0, 1);
        }
        // Down onto the floor a little: the floor first
        Row floor;
        if (asked != SWEPT) PURR_CHECK(row(0, asked, INTO, 0, &floor) && floor.d < 0.01f && floor.n.y > 0.99f);
        // One that rests on another box goes along it and past its end
        none(3, asked, UP);
        none(3, asked, LEFT);
        none(3, asked, RIGHT);
        // A step ahead is a wall, however low
        PURR_CHECK(row(4, asked, RIGHT, 0, &floor) && fabsf(floor.d - 2.0f) < 0.011f && floor.n.x < -0.99f);
    }
    // One that starts deep in the floor meets it there whichever way it goes, and its normal is the way out
    for (int way = 0; way < WAYS; way++) {
        Row floor;
        PURR_CHECK(row(5, ALL, way, 0, &floor) && floor.d == 0.0f && floor.n.y > 0.99f);
    }
    // A kinematic body that's 0.002 over a floor touches nothing, so it doesn't rest: its casts meet the floor there. Its
    // sweep, which starts wherever code says, goes along it
    Row first;
    for (int asked = 0; asked < SWEPT; asked++) PURR_CHECK(row(6, asked, RIGHT, 0, &first) && first.d == 0.0f && first.n.y > 0.99f);
    only(6, SWEPT, RIGHT, 4.5f, -1, 0);
    // Nor does a box that code gives, flush on a floor that no body rests on there, or whose way goes flush over another
    PURR_CHECK(row(7, ALL, RIGHT, 0, &first) && first.d == 0.0f && first.n.y > 0.99f);
    PURR_CHECK(row(7, ALL, RIGHT, 1, &first) && first.d > 0.0f);
    PURR_CHECK(row(8, ALL, RIGHT, 0, &first) && fabsf(first.d - 2.2f) < 0.011f);

    static purr_local local;
    static purr_views views;
    world.Clock.time = (ViewTime){.tick = 100, .alpha = 0.5f, .valid = true};
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    const Rewound_local *past = &local.Rewound_local;
    printf("    rewound: %d along at %.4f, %d down at %.4f, normal y %.2f\n", past->right, (double)past->far, past->down, (double)past->floor, (double)past->up.y);
    PURR_CHECK(past->all && past->right == 1 && fabsf(past->far - 4.5f) < 0.011f);
    PURR_CHECK(past->down == 1 && past->floor < 0.01f && past->up.y > 0.99f);
    purr_world_free(&world);
}
