// One-way platforms (one_way.purr): the package's OneWay, which Unity's PlatformEffector2D is baked into. A body jumps
// up through a platform and lands on it; one that stops inside a platform past its middle falls back through it, as
// Unity's own effector has it (Box2D keeps the touch off while the two still touch, in the world's image); one falls
// onto a platform from above; a box pressed into a platform's side slides down it where its sides have no friction,
// and is held where they have. The same of a world C makes again from the match's image before every tick, and of one
// made again once while the jumpers are inside their platforms, with the match's hash pinned; and of a match whose
// steps are shared out on the tick's threads, tick by tick.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oneway.h"
#include "purr/math.h"
#include "purr_test.h"

#ifdef BOX2D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b2t_forget(void);
void b2t_check(bool on, bool whenever);
void b2t_share_from(int32_t bodies);
int32_t b2t_shared_steps(void);

#define DT (1.0f / 60.0f)

// The match after its 240 ticks, on every platform and in every configuration
#define ONE_WAY_HASH UINT64_C(0x870b63ae5af5a5c7)

enum { TICKS = 240, INSIDE = 48 }; // INSIDE: a tick the second jumper is in its platform, the first through its own

static purr_world a;
static purr_world b;
static purr_world c;

// Lane `number`'s body and its Lane
static Box2D_Body body_of(const purr_world *w, const int number, Lane *lane)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Lane(w, e) || purr_get_Lane(w, e).number != number) continue;
        if (lane) *lane = purr_get_Lane(w, e);
        return purr_get_Box2D_Body(w, e);
    }
    return (Box2D_Body){0};
}

static bool near(const float x, const float y, const float by)
{
    return purr_abs_f(x - y) < by;
}

// `again`: C's world made from the match's image before every tick; `once`: before that tick alone
static void play(purr_world *w, const bool again, const int once)
{
    b2t_forget();
    b2t_check(true, true);
    purr_world_init(w, DT);
    for (int i = 0; i < TICKS; i++) {
        if (again || i == once) b2t_forget();
        purr_world_tick(w);
        if (i == INSIDE && !again && once < 0) {
            Lane lane;
            const Box2D_Body jumper = body_of(w, 1, &lane);
            printf("    at tick %d the second jumper is at %g, a meter tall in a platform from 2.75 to 3.25\n", i,
                   (double)jumper.position.y);
        }
    }
}

PURR_TEST(box2d_one_way_platforms)
{
    play(&a, false, -1);
    for (int n = 0; n < 5; n++) {
        Lane lane;
        const Box2D_Body body = body_of(&a, n, &lane);
        printf("    lane %d: at (%g, %g), highest %g\n", n, (double)body.position.x, (double)body.position.y,
               (double)lane.highest);
    }
    Lane lane;
    // Up through its platform (the top at 3.25), and on it: its middle half a meter over the top
    Box2D_Body body = body_of(&a, 0, &lane);
    PURR_CHECK(lane.highest > 4.25f);
    PURR_CHECK(near(body.position.y, 3.75f, 0.01f) && near(body.position.x, 0, 0.01f));
    // Into its platform past its middle (a meter tall, its top over 3.5 where the platform's middle is 3), and back
    // through it to the floor
    body = body_of(&a, 1, &lane);
    PURR_CHECK(lane.highest > 3.0f && lane.highest < 3.7f);
    PURR_CHECK(near(body.position.y, 0.5f, 0.01f) && near(body.position.x, 10, 0.01f));
    // Onto its platform from above
    body = body_of(&a, 2, &lane);
    PURR_CHECK(near(body.position.y, 3.75f, 0.01f) && near(body.position.x, 20, 0.01f));
    // Down the side with no friction, to the floor; held beside the side with it, over where its push ends
    body = body_of(&a, 3, &lane);
    PURR_CHECK(near(body.position.y, 0.5f, 0.01f));
    body = body_of(&a, 4, &lane);
    PURR_CHECK(body.position.y > 2.25f && near(body.position.x, 37.5f, 0.01f));

    // The same of a world C makes from the match's image before every tick, and of one made from it once, while the
    // jumpers are inside: what a touch is let through is in the image
    play(&b, true, -1);
    play(&c, false, INSIDE);
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&c));
    for (int n = 0; n < 5; n++) {
        const Box2D_Body x = body_of(&a, n, NULL), y = body_of(&b, n, NULL), z = body_of(&c, n, NULL);
        PURR_CHECK(memcmp(&x.position, &y.position, sizeof x.position) == 0);
        PURR_CHECK(memcmp(&x.position, &z.position, sizeof x.position) == 0);
    }
    printf("    the match's hash after %d ticks: 0x%016llx\n", TICKS, (unsigned long long)purr_world_hash(&a));
    PURR_CHECK(purr_world_hash(&a) == ONE_WAY_HASH);
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&c);
}

#ifdef BOX2D_TEST_JOBS
// The same match with its steps shared out on the tick's threads, where two bodies awake are enough to share one.
// Box2D asks the platforms' callbacks of each touch on its solver's threads, and holds a touch off in the world's image:
// a jumper goes up through its platform, one stops inside its own and falls back through it, and the boxes beside
// the sides are pressed into them every tick. Each tick's hash is one thread's.
PURR_TEST(box2d_one_way_platforms_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    b2t_forget();
    b2t_check(true, true);
    purr_world_init(&a, DT);
    purr_world_init(&b, DT);
    b2t_share_from(2);
    const int32_t before = b2t_shared_steps();
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        if (purr_world_hash(&a) != purr_world_hash(&b)) printf("    tick %d came out different\n", i);
        PURR_REQUIRE(purr_world_hash(&a) == purr_world_hash(&b));
    }
    const int32_t shared = b2t_shared_steps() - before;
    printf("    %d of the %d steps on %u threads were shared out\n", shared, TICKS, (unsigned)jobs->threads);
    PURR_CHECK(shared > TICKS / 2);
    // The second jumper was held off inside its platform, past its middle, and fell back to the floor
    Lane lane;
    const Box2D_Body held = body_of(&b, 1, &lane);
    PURR_CHECK(lane.highest > 3.0f && lane.highest < 3.7f);
    PURR_CHECK(near(held.position.y, 0.5f, 0.01f));
    PURR_CHECK(purr_world_hash(&b) == ONE_WAY_HASH);
    b2t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
