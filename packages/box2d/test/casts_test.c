// A collider's and a body's casts and a collider's ray (casts.purr,
// Physics.CastAll and RaycastAll of an entity and a body, PlaceOf, MiddleOf),
// with what Unity's own 2D physics answered of the same colliders where they
// were (unity-physics2d, item 2: Collider2D.Cast and Raycast, Rigidbody2D.Cast);
// and the same of a world made again from the match's image before every tick.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "casts.h"
#include "purr_test.h"

// bridge.c
void b2t_forget(void);
void b2t_check(bool on, bool whenever);

#define DT (1.0f / 50.0f)

// The match after its ticks, on every platform and in every configuration
#define CASTS_HASH UINT64_C(0xb42c16e156a59e75)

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
    return fabsf(x - y) < 0.0001f;
}

static bool at(const purr_float2 p, const float x, const float y)
{
    return fabsf(p.x - x) < 0.001f && fabsf(p.y - y) < 0.001f;
}

static void say(const Answers *s)
{
    printf("    %d ticks; cast %d first %.5f trigger %d at (%.5f, %.5f) normal (%.5f, %.5f) last %.5f wall %d\n", (int)s->ticks, s->casts,
           (double)s->castFirst, s->castFirstTrigger, (double)s->castPoint.x, (double)s->castPoint.y, (double)s->castNormal.x,
           (double)s->castNormal.y, (double)s->castLast, s->castLastWall);
    printf("    siblings %d first %.5f knob %d; left %d; solids %d first %.5f\n", s->siblings, (double)s->siblingFirst, s->siblingFirstKnob,
           s->left, s->solids, (double)s->solidFirst);
    printf("    body %d first %.5f fifth %.5f last %.5f\n", s->bodyCasts, (double)s->bodyFirst, (double)s->bodyFifth, (double)s->bodyLast);
    printf("    rays %d first %.5f knob %d at (%.5f, %.5f) last %.5f; wet %d %.5f water %d; knob's %d %.5f caster %d; down %d\n", s->rays,
           (double)s->rayFirst, s->rayFirstKnob, (double)s->rayPoint.x, (double)s->rayPoint.y, (double)s->rayLast, s->wet,
           (double)s->wetFirst, s->wetWater, s->knobRays, (double)s->knobRay, s->knobRayCaster, s->down);
    printf("    place (%.5f, %.5f) knob's (%.5f, %.5f) body's (%.5f, %.5f) middle (%.5f, %.5f) knob's (%.5f, %.5f); nothing %d %d\n", (double)s->place.x,
           (double)s->place.y, (double)s->knobPlace.x, (double)s->knobPlace.y, (double)s->bodyPlace.x, (double)s->bodyPlace.y, (double)s->middle.x, (double)s->middle.y,
           (double)s->knobMiddle.x, (double)s->knobMiddle.y, s->nothingCasts, s->nothingRays);
}

PURR_TEST(box2d_casts_as_unity_does)
{
    play(&a, false);
    const Answers *s = &a.Answers;
    say(s);
    PURR_CHECK(s->ticks == TICKS - 1); // From the tick after the one that spawns them
    // The box cast 10 to the right meets the trigger, the wall on 4, the water, the wall, each 0.005 short of its
    // face (Box2D's slop, as Unity's), its own circle passed over; the point is the middle of where the faces meet
    PURR_CHECK(s->casts == 4);
    PURR_CHECK(near(s->castFirst, 0.2895f) && s->castFirstTrigger);
    PURR_CHECK(at(s->castPoint, 993.3975f, 10.3f));
    PURR_CHECK(at(s->castNormal, -1, 0));
    PURR_CHECK(near(s->castLast, 0.3995f) && s->castLastWall);
    // ...its siblings met: the circle first, its radius less the slop short
    PURR_CHECK(s->siblings == 5);
    PURR_CHECK(near(s->siblingFirst, 0.1255f) && s->siblingFirstKnob);
    PURR_CHECK(s->left == 0);
    PURR_CHECK(s->solids == 3 && near(s->solidFirst, 0.3395f));
    // The body's: the circle's four and the box's, nearest first
    PURR_CHECK(s->bodyCasts == 8);
    PURR_CHECK(near(s->bodyFirst, 0.1155f) && near(s->bodyFifth, 0.2895f) && near(s->bodyLast, 0.3995f));
    // The ray from the box's middle: its sibling, then the rest at their faces
    PURR_CHECK(s->rays == 5);
    PURR_CHECK(near(s->rayFirst, 0.175f) && s->rayFirstKnob);
    PURR_CHECK(at(s->rayPoint, 991.75f, 10.3f));
    PURR_CHECK(near(s->rayLast, 0.45f));
    PURR_CHECK(s->wet == 1 && near(s->wetFirst, 0.415f) && s->wetWater);
    PURR_CHECK(s->knobRays == 1 && near(s->knobRay, 0.15f) && s->knobRayCaster);
    PURR_CHECK(s->down == 0);
    // Where they start: the body's place; the middle of the shapes' bounds
    PURR_CHECK(at(s->place, 990, 10) && at(s->knobPlace, 990, 10) && at(s->bodyPlace, 990, 10));
    PURR_CHECK(at(s->middle, 990, 10.3f) && at(s->knobMiddle, 992, 10.3f));
    PURR_CHECK(s->nothingCasts == 0 && s->nothingRays == 0);
    purr_world_free(&a);
}

PURR_TEST(box2d_casts_the_same_of_a_world_made_again)
{
    play(&a, false);
    play(&b, true);
    PURR_CHECK(memcmp(&a.Answers, &b.Answers, sizeof a.Answers) == 0);
    printf("    hash %016llx, again %016llx\n", (unsigned long long)purr_world_hash(&a), (unsigned long long)purr_world_hash(&b));
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    PURR_CHECK(purr_world_hash(&a) == CASTS_HASH);
    purr_world_free(&a);
    purr_world_free(&b);
}
