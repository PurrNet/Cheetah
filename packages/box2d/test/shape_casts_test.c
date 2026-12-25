// A shape cast's point (shape_casts.purr, Physics.Cast and CastAll of a box, a circle and a capsule from a place), with
// what Unity's own 2D physics answered of the same colliders where they were (Physics2D's
// BoxCast, CircleCast and CapsuleCast, measured in 6000.0.85f2); and the same of a world made again from the match's
// image before every tick.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "shapecasts.h"
#include "purr_test.h"

// bridge.c
void b2t_forget(void);
void b2t_check(bool on, bool whenever);

#define DT (1.0f / 50.0f)

// The match after its ticks, on every platform and in every configuration
#define SHAPE_CASTS_HASH UINT64_C(0xf8c80424eb02e1c5)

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

static bool near(const float x, const float y, const float within)
{
    return fabsf(x - y) <= within;
}

// A point to a tenth of a millimetre
static bool at(const purr_float2 p, const float x, const float y)
{
    return fabsf(p.x - x) <= 0.0001f && fabsf(p.y - y) <= 0.0001f;
}

static void show(const char *name, const purr_float2 p)
{
    printf("    %s (%.5f, %.5f)\n", name, (double)p.x, (double)p.y);
}

static void say(const Answers *s)
{
    printf("    %d ticks\n", (int)s->ticks);
    show("b1", s->b1); printf("      fraction %.5f\n", (double)s->b1f);
    show("b2", s->b2); show("b2 normal", s->b2n); show("b3", s->b3);
    show("b4", s->b4); printf("      fraction %.5f\n", (double)s->b4f);
    show("b5", s->b5); printf("      fraction %.5f\n", (double)s->b5f);
    show("b6", s->b6);
    show("b7", s->b7); printf("      fraction %.5f\n", (double)s->b7f);
    show("b8", s->b8); show("b8 normal", s->b8n);
    printf("    b2 all %d\n", s->b2s); show("b2 all's", s->b2all);
    show("c1", s->c1); printf("      fraction %.5f\n", (double)s->c1f);
    show("c2", s->c2); show("c3", s->c3); printf("      fraction %.5f\n", (double)s->c3f); show("c3 normal", s->c3n);
    printf("    c2 all %d\n", s->c2s); show("c2 all's", s->c2all);
    show("k1", s->k1); printf("      fraction %.5f\n", (double)s->k1f);
    show("k2", s->k2);
    show("k3", s->k3); printf("      fraction %.5f\n", (double)s->k3f);
    show("k4", s->k4); printf("      fraction %.5f\n", (double)s->k4f);
    printf("    k2 all %d\n", s->k2s); show("k2 all's", s->k2all);
    show("d1", s->d1); printf("      fraction %.5f\n", (double)s->d1f); show("d1 normal", s->d1n);
    show("d2", s->d2); printf("      fraction %.5f\n", (double)s->d2f);
    show("r1", s->r1);
    show("c1 bare", s->c1bare); show("b7 bare", s->b7bare);
}

PURR_TEST(box2d_shape_casts_as_unity_does)
{
    play(&a, false);
    const Answers *s = &a.Answers;
    say(s);
    PURR_CHECK(s->ticks == TICKS - 1); // From the tick after the one that spawns them
    // A box 1 across along +x at the wall: 0.005 short of its face (Box2D's slop, as Unity's), its point the middle of
    // where the faces meet, between the two (Box2D's own: on the wall's face, (4.5, 0), and over its top (4.5, 1.44))
    PURR_CHECK(at(s->b1, 4.4975f, 0) && near(s->b1f, 0.3995f, 0.0001f));
    // ...over the wall's top, the middle of where they're across, 1.3 to 2, and under its foot, -2 to -1.8. Unity's
    // are 1 cm nearer the box's middle, 1.64 and -1.89: its Box2D clips the wall's face to the box's sides less their
    // two skins, where ours clips it to the box's sides
    PURR_CHECK(at(s->b2, 4.4975f, 1.65f) && at(s->b2n, -1, 0));
    PURR_CHECK(at(s->b3, 4.4975f, -1.9f));
    PURR_CHECK(s->b2s == 1 && at(s->b2all, 4.4975f, 1.65f));
    // ...taller than the wall: the middle of the wall's face
    PURR_CHECK(at(s->b4, 4.4975f, 0) && near(s->b4f, 0.3495f, 0.0001f));
    // ...turned 45 and 10 degrees: the corner that meets it
    PURR_CHECK(at(s->b5, 4.4975f, 0.3f) && near(s->b5f, 0.37879f, 0.0001f));
    PURR_CHECK(at(s->b6, 4.4975f, -0.40558f));
    // ...at the round, the middle of the box's face with its skin, 4.015, and the round's, 4
    PURR_CHECK(at(s->b7, 4.0075f, 10) && near(s->b7f, 0.3505f, 0.0001f));
    // ...at the slope turned 30 degrees: its corner on the slope's face, the normal the face's
    PURR_CHECK(at(s->b8, 4.13037f, 20.50125f) && at(s->b8n, -0.86603f, -0.5f));
    // A circle a half across at the wall: the middle of the wall's face with its skin, 4.49, and the circle's, 4.505
    PURR_CHECK(at(s->c1, 4.4975f, 0) && near(s->c1f, 0.4005f, 0.0001f));
    PURR_CHECK(at(s->c2, 4.4975f, 1.8f));
    PURR_CHECK(s->c2s == 1 && at(s->c2all, 4.4975f, 1.8f));
    // ...at the round: Unity's Box2D stops two round shapes 1.5 cm into each other, where ours stops them 0.5 cm in
    // (its cast's target is their radii less three slops, ours less one), so it is 1 cm further along (fraction
    // 0.35456, point (4.02796, 10.2005), normal (-0.97938, 0.20202)) and the point 5 mm from Unity's
    PURR_CHECK(near(s->c3f, 0.35354f, 0.0001f) && at(s->c3, 4.02279f, 10.20017f) && at(s->c3n, -0.97966f, 0.20067f));
    // A capsule standing, lying, turned: the middle of where it meets the wall's face with its skin
    PURR_CHECK(at(s->k1, 4.4975f, 0) && near(s->k1f, 0.4005f, 0.0001f));
    PURR_CHECK(at(s->k2, 4.4975f, 1.55f));
    PURR_CHECK(s->k2s == 1 && at(s->k2all, 4.4975f, 1.55f));
    PURR_CHECK(at(s->k3, 4.4975f, 0) && near(s->k3f, 0.3505f, 0.0001f));
    PURR_CHECK(at(s->k4, 4.4975f, 0) && near(s->k4f, 0.3005f, 0.0001f));
    // A box down onto the wall's top from (5.2, 3): the middle of 4.7 to 5.5 (Unity's 5.09, as over the top above)
    PURR_CHECK(at(s->d1, 5.1f, 2.0025f) && near(s->d1f, 0.0495f, 0.0001f) && at(s->d1n, 0, 1));
    // ...from in the wall: met where it starts, the middle of where they overlap (Unity's says a normal, (-1, 0))
    PURR_CHECK(at(s->d2, 4.8f, 0) && s->d2f == 0);
    PURR_CHECK(at(s->r1, 4.5f, 0));
    // The package's own, with no skin: the middle of the circle's 4.505 and the face's 4.5, of the box's 4.005 and the
    // round's 4
    PURR_CHECK(at(s->c1bare, 4.5025f, 0) && at(s->b7bare, 4.0025f, 10));
    purr_world_free(&a);
}

PURR_TEST(box2d_shape_casts_the_same_of_a_world_made_again)
{
    play(&a, false);
    play(&b, true);
    PURR_CHECK(memcmp(&a.Answers, &b.Answers, sizeof a.Answers) == 0);
    printf("    hash %016llx, again %016llx\n", (unsigned long long)purr_world_hash(&a), (unsigned long long)purr_world_hash(&b));
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    PURR_CHECK(purr_world_hash(&a) == SHAPE_CASTS_HASH);
    purr_world_free(&a);
    purr_world_free(&b);
}
