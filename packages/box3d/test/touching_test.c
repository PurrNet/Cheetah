// What the Box3D package says of bodies that touch (touching.purr): whether a
// touch was a sensor's (Touched.sensor, Parted.sensor), and where two bodies
// touch, asked where it's wanted (Physics.Touching): each point of the pair a
// Touched named, in its handler, and the points of a crate at rest, the same
// asked of a world made again from the match's image. Unity's OnTriggerEnter
// and OnCollisionEnter are told apart by the first, and a Collision's
// contacts and impulse are the second (compiler/csharp, Unity's physics
// messages).

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "touching.h"
#include "purr/math.h"
#include "purr_test.h"

// bridge.c
void b3t_forget(void);
void b3t_check(bool on, bool whenever);

#define DT (1.0f / 60.0f)

// The match after its 240 ticks, on every platform and in every configuration (moved when Body gained its mass
// and Box its rotation, 2026-12-05: the match's bytes, not what the bodies did)
#define TOUCHING_HASH UINT64_C(0x15556c4700332b62)

enum { TICKS = 240 };

static purr_world a;
static purr_world b;

typedef bool has_fn(const purr_world *, purr_entity);

// The one entity with this component
static purr_entity the(const purr_world *w, has_fn *has)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (has(w, e)) return e;
    }
    return (purr_entity){0};
}

static Heard heard_by(const purr_world *w, has_fn *has)
{
    return purr_get_Heard(w, the(w, has));
}

static bool near(const float x, const float y, const float by)
{
    return purr_abs_f(x - y) < by;
}

static void play(purr_world *w, const bool again)
{
    b3t_forget();
    b3t_check(true, true);
    purr_world_init(w, DT);
    for (int i = 0; i < TICKS; i++) {
        if (again) b3t_forget(); // C's world made from the match's image before every tick
        purr_world_tick(w);
    }
}

static void say(const char *who, const Heard *h)
{
    printf("    %s: %d touched (%d a sensor's), %d parted (%d a sensor's); asked %d, %d points, normal (%g %g %g), at (%g %g %g), "
           "%g apart\n",
           who, (int)h->touched, (int)h->sensed, (int)h->parted, (int)h->unsensed, (int)h->asked, (int)h->points, (double)h->normal.x,
           (double)h->normal.y, (double)h->normal.z, (double)h->point.x, (double)h->point.y, (double)h->point.z, (double)h->separation);
}

PURR_TEST(box3d_says_which_touches_are_sensors)
{
    play(&a, false);
    const Heard gate = heard_by(&a, purr_has_Gate);
    const Heard crate = heard_by(&a, purr_has_Crate);
    const Heard floor = heard_by(&a, purr_has_Floor);
    const Heard table = heard_by(&a, purr_has_Table);
    say("gate", &gate);
    say("crate", &crate);
    say("floor", &floor);
    say("table", &table);
    // The gate is a sensor: what it heard was all a sensor's, and the crate heard it come and go as one
    PURR_CHECK(gate.touched == 1 && gate.sensed == 1 && gate.parted == 1 && gate.unsensed == 1);
    PURR_CHECK(crate.touched == 2 && crate.sensed == 1 && crate.parted == 1 && crate.unsensed == 1);
    // The floor met the crate and the table's leg, and no sensor
    PURR_CHECK(floor.touched == 2 && floor.sensed == 0 && floor.parted == 0);
    PURR_CHECK(table.touched == 1 && table.sensed == 0);
    purr_world_free(&a);
}

PURR_TEST(box3d_says_where_bodies_touch_in_the_handler)
{
    play(&a, false);
    const Heard crate = heard_by(&a, purr_has_Crate);
    const Heard floor = heard_by(&a, purr_has_Floor);
    const Heard table = heard_by(&a, purr_has_Table);
    // As the crate met the floor: the floor pushes it up, at the floor's top
    PURR_CHECK(crate.asked && crate.points >= 1);
    PURR_CHECK(near(crate.normal.x, 0, 0.001f) && near(crate.normal.y, 1, 0.001f) && near(crate.normal.z, 0, 0.001f));
    PURR_CHECK(near(crate.point.y, 0, 0.25f) && near(crate.point.x, 0, 0.51f) && near(crate.point.z, 0, 0.51f));
    // ...and the floor is pushed down, by the crate and by the table's leg, whose points name the leg
    PURR_CHECK(floor.asked && floor.points >= 1 && near(floor.normal.y, -1, 0.001f));
    PURR_CHECK(table.asked && table.points >= 1 && near(table.normal.y, 1, 0.001f));
    PURR_CHECK(near(table.point.x, 6, 0.21f) && near(table.point.y, 0, 0.25f));
    purr_world_free(&a);
}

PURR_TEST(box3d_says_where_a_body_at_rest_touches)
{
    play(&a, false);
    const Pressed p = a.Pressed;
    const float gravity = -a.Box3D_Physics.gravity.y;
    const float weight = 1000.0f * gravity * DT; // A crate a meter wide weighs a ton: what the floor gives it in a tick
    printf("    the crate at rest: %d points, normals adding to (%g %g %g), impulse %g (its weight over a tick, %g), "
           "lowest %g, %g apart at most\n",
           (int)p.points, (double)p.normal.x, (double)p.normal.y, (double)p.normal.z, (double)p.impulse, (double)weight,
           (double)p.lowest, (double)p.deepest);
    PURR_CHECK(p.ticks > 100 && p.points == 4);
    PURR_CHECK(near(p.normal.y, 4, 0.001f) && near(p.normal.x, 0, 0.001f) && near(p.normal.z, 0, 0.001f));
    PURR_CHECK(near(p.impulse, weight, weight * 0.05f));
    PURR_CHECK(near(p.lowest, 0, 0.001f) && p.deepest > -0.005f && p.deepest < 0.005f);
    PURR_CHECK(purr_entity_equal(p.other, the(&a, purr_has_Floor)) && purr_entity_equal(p.part, the(&a, purr_has_Crate))
               && purr_entity_equal(p.otherPart, p.other));

    // The same of a world C makes from the match's image before every tick: contacts are in it
    play(&b, true);
    PURR_CHECK(memcmp(&a.Pressed, &b.Pressed, sizeof a.Pressed) == 0);
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    printf("    the match's hash after %d ticks: 0x%016llx\n", TICKS, (unsigned long long)purr_world_hash(&a));
    PURR_CHECK(purr_world_hash(&a) == TOUCHING_HASH);
    purr_world_free(&a);
    purr_world_free(&b);
}
