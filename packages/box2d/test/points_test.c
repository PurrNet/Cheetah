// Points and distances (points.purr, Physics.Contains, ClosestPoint and
// Distance), with what Unity's own 2D physics answered of the same colliders
// where they were (unity-physics2d, item 2): OverlapPoint with no skin,
// ClosestPoint and Distance with its Default Contact Offset, 0.01, on polygons
// and none on circles; and the same of a world made again from the match's
// image before every tick.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "points.h"
#include "purr_test.h"

// bridge.c
void b2t_forget(void);
void b2t_check(bool on, bool whenever);

#define DT (1.0f / 50.0f)

// The match after its ticks, on every platform and in every configuration
#define POINTS_HASH UINT64_C(0xc7189c295d105daa)

enum { TICKS = 3 };

static purr_world a;
static purr_world b;

static void play(purr_world *w, const bool again)
{
    b2t_forget();
    b2t_check(true, true);
    purr_world_init(w, DT);
    for (int i = 0; i < TICKS; i++) {
        if (again) b2t_forget(); // C's world made from the match's image before every tick
        purr_world_tick(w);
    }
}

static bool near(const float x, const float y)
{
    return fabsf(x - y) < 0.001f;
}

static bool at(const purr_float2 p, const float x, const float y)
{
    return near(p.x, x) && near(p.y, y);
}

static void say_apart(const char *name, const Box2D_Separation *s)
{
    printf("    %s: distance %.5f a (%.5f, %.5f) b (%.5f, %.5f) normal (%.5f, %.5f) overlapped %d valid %d\n", name, (double)s->distance,
           (double)s->pointA.x, (double)s->pointA.y, (double)s->pointB.x, (double)s->pointB.y, (double)s->normal.x, (double)s->normal.y,
           s->overlapped, s->valid);
}

static void say(const Answers *s)
{
    printf("    %d ticks; square edge %d out %d corner %d; round edge %d out %d; turned corner %d out %d side %d; pair box %d circle %d "
           "between %d own %d; nothing %d\n",
           (int)s->ticks, s->squareEdge, s->squareOut, s->squareCorner, s->roundEdge, s->roundOut, s->turnedCorner, s->turnedOut,
           s->turnedSide, s->pairBox, s->pairCircle, s->pairBetween, s->pairOwn, s->nothing);
    printf("    nearest: box (%.5f, %.5f) circle (%.5f, %.5f) own (%.5f, %.5f) inside (%.5f, %.5f) nothing (%.5f, %.5f)\n",
           (double)s->nearBox.x, (double)s->nearBox.y, (double)s->nearCircle.x, (double)s->nearCircle.y, (double)s->nearOwn.x,
           (double)s->nearOwn.y, (double)s->nearInside.x, (double)s->nearInside.y, (double)s->nearNothing.x, (double)s->nearNothing.y);
    say_apart("a-b", &s->ab);
    say_apart("b-a", &s->ba);
    say_apart("a-c", &s->ac);
    say_apart("a-d", &s->ad);
    say_apart("a-e", &s->ae);
    say_apart("e-f", &s->ef);
    say_apart("g-h", &s->gh);
    say_apart("g's box-h", &s->gBoxH);
    say_apart("g's circle-h", &s->gCircleH);
    say_apart("a-nothing", &s->aNothing);
}

// As Unity's ColliderDistance2D said it
static bool apart(const Box2D_Separation *s, const float distance, const float ax, const float ay, const float bx, const float by,
                  const float nx, const float ny)
{
    return s->valid && s->overlapped == (distance < 0) && near(s->distance, distance) && at(s->pointA, ax, ay) && at(s->pointB, bx, by)
           && at(s->normal, nx, ny);
}

PURR_TEST(box2d_says_points_and_distances_as_unity_does)
{
    play(&a, false);
    const Answers *s = &a.Answers;
    say(s);
    PURR_CHECK(s->ticks == TICKS - 1); // From the tick after the one that spawns them
    // A point on an edge or a corner is in, one 5 mm out is not: no skin
    PURR_CHECK(s->squareEdge && !s->squareOut && s->squareCorner);
    PURR_CHECK(s->roundEdge && !s->roundOut);
    PURR_CHECK(s->turnedCorner && !s->turnedOut && !s->turnedSide);
    // A body's by every shape, its parts' too; a collider's by its own
    PURR_CHECK(s->pairBox && s->pairCircle && !s->pairBetween && !s->pairOwn);
    PURR_CHECK(!s->nothing);
    // The nearest point: a box's with the skin, a circle's without; a point inside is itself; nothing's the point
    PURR_CHECK(at(s->nearBox, 955, 10.51f));
    PURR_CHECK(at(s->nearCircle, 955, 11.5f));
    PURR_CHECK(at(s->nearOwn, 955, 10.51f));
    PURR_CHECK(at(s->nearInside, 955.2f, 10.1f));
    PURR_CHECK(at(s->nearNothing, 1, 2));
    // Two boxes 2 apart are 1.98 by their skins, the normal from the second to the first
    PURR_CHECK(apart(&s->ab, 1.98f, 960.51f, 10, 962.49f, 10, -1, 0));
    PURR_CHECK(apart(&s->ba, 1.98f, 962.49f, 10, 960.51f, 10, 1, 0));
    // Faces across from each other meet at the middle of where they are
    PURR_CHECK(apart(&s->ac, 1.98f, 960.51f, 10.25f, 962.49f, 10.25f, -1, 0));
    // Over each other by 0.2 they're -0.22, the normal from the first into the second, at the middle of the faces
    PURR_CHECK(apart(&s->ad, -0.22f, 960.51f, 10, 960.29f, 10, 1, 0));
    // A box and a circle: the box's skin only
    PURR_CHECK(apart(&s->ae, 1.99f, 960, 10.51f, 960, 12.5f, 0, -1));
    // A circle and a turned box's corner, with its skin
    PURR_CHECK(apart(&s->ef, 1.7829f, 960.5f, 13, 962.2829f, 13, -1, 0));
    // A body's by the nearest of its shapes: its part's circle; its box's on its own
    PURR_CHECK(apart(&s->gh, 0.99f, 972.5f, 10, 973.49f, 10, -1, 0));
    PURR_CHECK(apart(&s->gBoxH, 2.98f, 970.51f, 10, 973.49f, 10, -1, 0));
    PURR_CHECK(apart(&s->gCircleH, 0.99f, 972.5f, 10, 973.49f, 10, -1, 0));
    // Of an entity with no shape: not valid, all nothing
    PURR_CHECK(!s->aNothing.valid && s->aNothing.distance == 0 && !s->aNothing.overlapped);
    purr_world_free(&a);
}

PURR_TEST(box2d_says_the_same_points_of_a_world_made_again)
{
    play(&a, false);
    play(&b, true);
    PURR_CHECK(memcmp(&a.Answers, &b.Answers, sizeof a.Answers) == 0);
    printf("    hash %016llx, again %016llx\n", (unsigned long long)purr_world_hash(&a), (unsigned long long)purr_world_hash(&b));
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    PURR_CHECK(purr_world_hash(&a) == POINTS_HASH);
    purr_world_free(&a);
    purr_world_free(&b);
}
