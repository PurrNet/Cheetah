// What touches a collider or a body (touches.purr, Physics.Touches): a shape
// another touches with points, a sensor's visitor from both sides, by the
// other's category, once each, and the same of a world made again from the
// match's image before every tick. What Unity's own 2D physics answered of the
// same in its IsTouching, IsTouchingLayers and GetContacts of colliders
// (unity-physics2d, item 2: a trigger counts from both sides, and by its
// layer), where Box2D's answer differs said (a sensor never has another).

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "touches.h"
#include "purr_test.h"

// bridge.c
void b2t_forget(void);
void b2t_check(bool on, bool whenever);

#define DT (1.0f / 50.0f)

// The match after its ticks, on every platform and in every configuration
#define TOUCHES_HASH UINT64_C(0xb13881ecb499c537)

enum { TICKS = 60 };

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

static void say(const Answers *s)
{
    printf("    %d ticks; crate-floor %d floor-crate %d cap-floor %d body-floor %d; crate-trigger %d trigger-crate %d body-trigger %d cap-trigger %d "
           "sensed %d; counts crate %d body %d trigger %d cap %d\n",
           (int)s->ticks, s->crateFloor, s->floorCrate, s->capFloor, s->bodyFloor, s->crateTrigger, s->triggerCrate, s->bodyTrigger,
           s->capTrigger, s->triggerSensed, (int)s->crateCount, (int)s->bodyCount, (int)s->triggerCount, (int)s->capCount);
    printf("    categories: crate on 16 %d on 1 %d on 256 %d; trigger on 16 %d on 1 %d; crate2 on 16 %d on 1 %d\n", s->crateOn16, s->crateOn1,
           s->crateOn256, s->triggerOn16, s->triggerOn1, s->crate2On16, s->crate2On1);
    printf("    sensors: watcher-ledge %d ledge-watcher %d watcher-gate %d; drop-floor %d floor-drop %d\n", s->watcherLedge, s->ledgeWatcher,
           s->watcherGate, s->dropFloor, s->floorDrop);
}

PURR_TEST(box2d_says_what_touches_a_collider_and_a_body)
{
    play(&a, false);
    const Answers *s = &a.Answers;
    say(s);
    PURR_CHECK(s->ticks == TICKS - 1); // From the tick after the one that spawns them
    // A shape with points both ways, the body by its box, the part over it nothing
    PURR_CHECK(s->crateFloor && s->floorCrate && s->bodyFloor);
    PURR_CHECK(purr_entity_equal(s->bodyFloorPart, the(&a, purr_has_Crate)));
    PURR_CHECK(!s->capFloor && s->capCount == 0);
    // A sensor touches what's in it, and what's in it touches the sensor, as Unity's trigger does
    PURR_CHECK(s->crateTrigger && s->triggerCrate && s->bodyTrigger && s->triggerSensed);
    PURR_CHECK(!s->capTrigger);
    PURR_CHECK(s->crateCount == 2 && s->bodyCount == 2 && s->triggerCount == 1);
    // By the other's category: the sensor's 16 is the crate's, the floor's 1 too, nobody's 256; the sensor itself isn't
    // its own
    PURR_CHECK(s->crateOn16 && s->crateOn1 && !s->crateOn256);
    PURR_CHECK(!s->triggerOn16 && s->triggerOn1);
    PURR_CHECK(s->crate2On16 && !s->crate2On1);
    // A kinematic body's sensor has the solid it's over, which has it; a dynamic body's sensor its floor
    PURR_CHECK(s->watcherLedge && s->ledgeWatcher);
    PURR_CHECK(s->dropFloor && s->floorDrop);
    // Box2D's, unlike Unity's: a sensor never has another sensor in it
    PURR_CHECK(!s->watcherGate);
    // Where a collider touches: the crate's box at its two corners, pushed up from the floor; its part nowhere; the
    // floor at the same two, pushed down from the crate
    PURR_CHECK(s->cratePoints == 2 && s->crateNormalY > 0.99f && purr_entity_equal(s->crateOther, the(&a, purr_has_Floor)));
    PURR_CHECK(s->capPoints == 0);
    PURR_CHECK(s->floorPoints == 2 && s->floorNormalY < -0.99f && purr_entity_equal(s->floorOther, the(&a, purr_has_Crate))
               && purr_entity_equal(s->floorPart, the(&a, purr_has_Floor)));
    // ...and one of another kind than a box: a ball at one, a wedge at its two corners
    PURR_CHECK(s->ballPoints == 1 && s->ballNormalY > 0.99f);
    PURR_CHECK(s->wedgePoints == 2 && s->wedgeNormalY > 0.99f);
    purr_world_free(&a);
}

PURR_TEST(box2d_says_the_same_of_a_world_made_again)
{
    play(&a, false);
    play(&b, true);
    PURR_CHECK(memcmp(&a.Answers, &b.Answers, sizeof a.Answers) == 0);
    printf("    hash %016llx, again %016llx\n", (unsigned long long)purr_world_hash(&a), (unsigned long long)purr_world_hash(&b));
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    PURR_CHECK(purr_world_hash(&a) == TOUCHES_HASH);
    purr_world_free(&a);
    purr_world_free(&b);
}
