// Shapes made again of other fields at a one-way platform (one_way_resized.purr): a body that a platform is letting
// through goes on through it as its collider, or the platform's, changes size or anything else of it, as in Unity
// 6000.3 (a jumper that crouches inside a platform falls back through it). One that stands on the platform stands on,
// with no touch begun or ended, and falls where what it is from then on doesn't meet the platform. The same from a
// snapshot of any tick, where C's world is made again from the match's image before every tick, where the steps are
// shared out on the tick's threads, and where the tick that changes it is one the match's time scale holds.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "one_way_resized.h"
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

enum { TICKS = 260, LOOKED = 138, HELD = 10 }; // LOOKED: a tick at which what fell hasn't got far

// The match after its ticks, on every platform and in every configuration
#define RESIZED_HASH UINT64_C(0x1ba86962f77c69ee)

typedef struct lane {
    const char *name;
    bool stands; // On the platform at the end, its feet at 9.25; else it has fallen
} lane;

static const lane lanes[Lanes_Count] = {
    [Lanes_Left] = {"left alone", false},
    [Lanes_Crouch] = {"crouches", false},
    [Lanes_Crouching] = {"crouches bit by bit", false},
    [Lanes_Early] = {"crouches before it's there", false},
    [Lanes_Narrow] = {"the platform narrower", false},
    [Lanes_NarrowCrouch] = {"both", false},
    [Lanes_Slippery] = {"its friction", false},
    [Lanes_Layer] = {"its category", false},
    [Lanes_Capsule] = {"crouches, a capsule", false},
    [Lanes_Polygon] = {"crouches, a polygon", false},
    [Lanes_Pieces] = {"crouches, two pieces", false},
    [Lanes_OverSegment] = {"crouches in a segment", false},
    [Lanes_OverPieces] = {"crouches in tiles", false},
    [Lanes_Tiles] = {"the tiles made again", false},
    [Lanes_TilesPieces] = {"...and its two pieces", false},
    [Lanes_Turned] = {"the platform turned", true},
    [Lanes_TurnedCrouch] = {"...and it crouches", true},
    [Lanes_TurnedNarrow] = {"...and the platform narrower", true},
    [Lanes_StandCrouching] = {"stands, crouches bit by bit", true},
    [Lanes_StandNarrow] = {"stands, the platform narrower", true},
    [Lanes_StandNothing] = {"stands, crouches, meets nothing", false},
    [Lanes_StandSensor] = {"stands, crouches, a sensor", false},
    [Lanes_StandIgnored] = {"stands, crouches, its layer ignored", false},
};

static bool near(const float x, const float y, const float by)
{
    return purr_abs_f(x - y) < by;
}

static Box2D_Body jumper_of(const purr_world *w, const int number, Jumper *jumper)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Jumper(w, e) || (int)purr_get_Jumper(w, e).lane != number) continue;
        *jumper = purr_get_Jumper(w, e);
        return purr_get_Box2D_Body(w, e);
    }
    return (Box2D_Body){0};
}

static Box2D_Body pair_of(const purr_world *w, const int number)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Pair(w, e) && purr_get_Pair(w, e).lane == number) return purr_get_Box2D_Body(w, e);
    }
    return (Box2D_Body){0};
}

static Box2D_Body sleeper_of(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Sleeper(w, e)) return purr_get_Box2D_Body(w, e);
    }
    return (Box2D_Body){0};
}

// How each lane is at LOOKED, and with `heard` which touches it was told of
static void look(const purr_world *w, const bool heard)
{
    Jumper left;
    const float fell = jumper_of(w, Lanes_Left, &left).position.y;
    for (int n = 0; n < Lanes_Count; n++) {
        Jumper jumper;
        const Box2D_Body body = jumper_of(w, n, &jumper);
        const float y = body.position.y;
        bool right;
        int touched = 1, parted = 0;
        if (lanes[n].stands) right = near(y, 11.25f, 0.02f);
        else if (n >= Lanes_StandCrouching) {
            right = y < 8;
            parted = 1;
        } else { // As the one that's left alone: nothing pushed it
            right = near(y, fell, 0.01f) && near(jumper.highest, left.highest, 0.01f);
            touched = 0;
        }
        if (heard) right = right && jumper.touched == touched && jumper.parted == parted;
        printf("    %-36s highest %.2f, at %.2f, touched %d, parted %d%s\n", lanes[n].name, (double)jumper.highest, (double)y,
               jumper.touched, jumper.parted, right ? "" : "   <- wrong");
        PURR_CHECK(right);
    }
    PURR_CHECK(fell < 8);
}

static void start(purr_world *w, const bool hold)
{
    b2t_forget();
    b2t_check(true, true);
    purr_world_init(w, DT);
    w->Made.hold = hold;
}

PURR_TEST(box2d_one_way_resized)
{
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    purr_world w = {0};
    start(&w, false);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        if (i % 10 == 9) purr_world_copy(&saved[i], &w);
        if (i + 1 == LOOKED) look(&w, true);
        if (i + 1 == 145) PURR_CHECK(sleeper_of(&w).asleep);
    }
    for (int n = 0; n < 2; n++) {
        const float y = pair_of(&w, n).position.y;
        printf("    a pair through a group, %s: at %.2f\n", n ? "its upper box growing" : "left alone", (double)y);
        PURR_CHECK(y < -2);
    }
    const Box2D_Body sleeper = sleeper_of(&w);
    printf("    asleep through a platform made again: at (%.2f, %.2f)\n", (double)sleeper.position.x, (double)sleeper.position.y);
    PURR_CHECK(near(sleeper.position.x, -80, 1) && near(sleeper.position.y, 2, 0.01f));
    printf("    the match's hash after %d ticks: 0x%016llx\n", TICKS, (unsigned long long)went[TICKS - 1]);
    PURR_CHECK(went[TICKS - 1] == RESIZED_HASH);

    for (int way = 0; way < 2; way++) {
        for (int from = 9; from < TICKS - 1; from += 10) {
            purr_world_copy(&w, &saved[from]);
            for (int i = from + 1; i < TICKS; i++) {
                if (way == 1) b2t_forget();
                purr_world_tick(&w);
                if (purr_world_hash(&w) != went[i]) printf("    way %d from %d: tick %d came out different\n", way, from + 1, i + 1);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    for (int i = 9; i < TICKS; i += 10) purr_world_free(&saved[i]);
    purr_world_free(&w);
}

// Ten ticks from the one that changes the shapes have no step: they're made again there all the same, some of them each
// tick, and the next step has each platform let through what it did
PURR_TEST(box2d_one_way_resized_in_ticks_without_a_step)
{
    purr_world whole = {0}, w = {0};
    start(&whole, false);
    for (int i = 0; i < LOOKED; i++) purr_world_tick(&whole);
    Jumper jumper;
    const float fell = jumper_of(&whole, Lanes_Left, &jumper).position.y;
    for (int again = 0; again < 2; again++) {
        start(&w, true);
        for (int i = 0; i < LOOKED + HELD; i++) {
            if (again) b2t_forget();
            purr_world_tick(&w);
        }
        PURR_CHECK(jumper_of(&w, Lanes_Left, &jumper).position.y == fell); // As many steps
        look(&w, false);
        purr_world_free(&w);
    }
    purr_world_free(&whole);
}

#ifdef BOX2D_TEST_JOBS
// The steps shared out on the tick's threads, each tick's hash one thread's
PURR_TEST(box2d_one_way_resized_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world a = {0}, b = {0};
    start(&a, false);
    purr_world_init(&b, DT);
    b2t_share_from(2);
    const int32_t before = b2t_shared_steps();
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        if (purr_world_hash(&a) != purr_world_hash(&b)) printf("    tick %d came out different\n", i + 1);
        PURR_REQUIRE(purr_world_hash(&a) == purr_world_hash(&b));
    }
    PURR_CHECK(b2t_shared_steps() - before > TICKS / 2);
    PURR_CHECK(purr_world_hash(&b) == RESIZED_HASH);
    b2t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
