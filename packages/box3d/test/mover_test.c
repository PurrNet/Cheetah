// Characters moved by code (mover.purr): each walker, a CharacterController's capsule on a kinematic body, walks the
// floor at full speed and rests the skin width above it, grounded; stops at a wall, touching it on its side; climbs
// ground at 30 degrees and not at 60; takes a step under its step offset and not one over it; walks off a ledge and
// lands grounded; is pushed out of the way by a kinematic box sent into it; and stops at a dynamic box, which it
// doesn't move. A motion that isn't a number moves nothing, and a capsule with a radius under 0 or shorter than it's
// wide moves as the sizes it can have. Walked by SimpleMove it falls straight down as gravity takes it, lands and walks;
// off a ledge it goes on at the speed it walked at, whatever it's asked for in the air, also once it's past a wall that
// stopped it there. A Move that takes it to the ground ends its fall, and the next begins from none. Off, it isn't moved, and a box dropped on it falls through it, as one does through a walker that lets
// bodies through, which stands on the floor still; a box dropped on one that stands lands on its head. A match set back
// to a snapshot has the same hashes tick by tick, as has one whose steps are shared out on the tick's threads.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "mover.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
void b3t_share_from(int32_t bodies);
int32_t b3t_shared_steps(void);

// The ticks mover_snapshot_replay hashes, from the 4th
#define MOVER_HASH UINT64_C(0xe6ea9f8f4cac900d)

enum { SIDES = 1, ABOVE = 2, BELOW = 4 };
enum { OPEN, WALL, GENTLE, STEEP, LOW_STEP, HIGH_STEP, LEDGE, PUSHED, BOXED, BROKEN, NO_RADIUS, SHORT, SIMPLE, OFF, THROUGH, STANDS, AIRBORNE, HOPS, WALKERS };

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void ticks(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Mover.tick < tick) ticks(w, 1);
}

static purr_entity walker(purr_world *w, const int lane)
{
    return *(const purr_entity *)purr_list_at(w->Mover.walkers, lane, sizeof(purr_entity));
}

static purr_float3 at(purr_world *w, const int lane)
{
    return purr_get_Box3D_Body(w, walker(w, lane)).position;
}

static int32_t flags(purr_world *w, const int lane)
{
    return purr_get_Box3D_CharacterController(w, walker(w, lane)).collisionFlags;
}

static int32_t along(purr_world *w, const int lane)
{
    return purr_get_Walker(w, walker(w, lane)).along;
}

static void said(purr_world *w, const int lane, const char *what)
{
    const purr_float3 p = at(w, lane);
    printf("    tick %d, walker %d%s: (%.4f, %.4f, %.4f), its move along touched %d, its fall %d\n", w->Mover.tick, lane, what,
           (double)p.x, (double)p.y, (double)p.z, along(w, lane), flags(w, lane));
}

// The box dropped on walker OFF, THROUGH or STANDS
static purr_float3 dropped(purr_world *w, const int lane)
{
    return purr_get_Box3D_Body(w, *(const purr_entity *)purr_list_at(w->Mover.dropped, lane - OFF, sizeof(purr_entity))).position;
}

static bool near(const float a, const float b, const float within)
{
    return fabsf(a - b) <= within;
}

static bool finite(const purr_float3 p)
{
    return isfinite(p.x) && isfinite(p.y) && isfinite(p.z);
}

// Each lane at tick 60, where every walker has met what's in its lane, and a few at the ticks between
PURR_TEST(box3d_mover_walks)
{
    purr_world w = {0};
    start(&w);
    // The match's first tick has no world to meet: the move is taken whole, touching nothing
    tick_to(&w, 1);
    PURR_CHECK(near(at(&w, OPEN).x, 0.1f, 1e-6f) && flags(&w, OPEN) == 0);
    bool fell = false, dropping = false; // The walker off the ledge, in the air on its way down; SimpleMove's
    while (w.Mover.tick < 60) {
        ticks(&w, 1);
        const purr_float3 p = at(&w, LEDGE);
        fell |= p.x > 2 && p.y < 2 && p.y > 0.5f && !(flags(&w, LEDGE) & BELOW);
        const purr_float3 q = at(&w, SIMPLE);
        dropping |= q.x == 0 && q.y < 1 && q.y > 0.2f && !(flags(&w, SIMPLE) & BELOW);
        // Moved to the floor and up again in the 12th tick, it falls from there as from rest: 20 ticks of it
        if (w.Mover.tick == 31) PURR_CHECK(at(&w, HOPS).x == 0 && near(at(&w, HOPS).y, 2.08f - 10.0f * 20 * 21 / 7200, 0.002f));
    }
    for (int lane = 0; lane < WALKERS; lane++) said(&w, lane, "");
    for (int lane = 0; lane < WALKERS; lane++) PURR_CHECK(finite(at(&w, lane)));
    // At full speed on the floor, the skin width above it and grounded
    PURR_CHECK(near(at(&w, OPEN).x, 6, 1e-4f) && near(at(&w, OPEN).y, 0.08f, 0.002f));
    PURR_CHECK(flags(&w, OPEN) == BELOW && along(&w, OPEN) == BELOW);
    // At the wall, whose face is at 2.9: its radius and its skin from it, touching it on its side
    PURR_CHECK(near(at(&w, WALL).x, 2.9f - 0.5f - 0.08f, 0.003f) && near(at(&w, WALL).y, 0.08f, 0.002f));
    PURR_CHECK(along(&w, WALL) & SIDES);
    // Up the ground at 30 degrees at full speed along x, its lower sphere on it
    PURR_CHECK(near(at(&w, GENTLE).x, 6, 1e-4f) && near(at(&w, GENTLE).y, 0.8625f, 0.003f) && (flags(&w, GENTLE) & BELOW));
    // ...and at the foot of the ground at 60, which is a wall: the skin from it along its way, as PhysX's
    PURR_CHECK(near(at(&w, STEEP).x, 4.5615f, 0.003f) && near(at(&w, STEEP).y, 0.08f, 0.002f) && (along(&w, STEEP) & SIDES));
    // Up the step 0.25 high and along it; at the one 0.5 high, the round of its lower sphere on its edge
    PURR_CHECK(near(at(&w, LOW_STEP).x, 6, 1e-4f) && near(at(&w, LOW_STEP).y, 0.33f, 0.002f));
    PURR_CHECK(near(at(&w, HIGH_STEP).x, 1.4255f, 0.003f) && near(at(&w, HIGH_STEP).y, 0.08f, 0.002f) && (along(&w, HIGH_STEP) & SIDES));
    // Off the ledge, through the air, and on the floor
    PURR_CHECK(fell);
    PURR_CHECK(near(at(&w, LEDGE).x, 6, 1e-4f) && near(at(&w, LEDGE).y, 0.08f, 0.002f) && flags(&w, LEDGE) == BELOW);
    // At the dynamic box, whose face is at 2.5, which it doesn't move
    PURR_CHECK(near(at(&w, BOXED).x, 2.5f - 0.5f - 0.08f, 0.003f) && (along(&w, BOXED) & SIDES));
    const purr_float3 box = purr_get_Box3D_Body(&w, w.Mover.box).position;
    PURR_CHECK(near(box.x, 3, 1e-3f) && near(box.z, 20, 1e-3f));
    // A motion that isn't a number moves nothing and touches nothing; its fall, which is, does
    PURR_CHECK(at(&w, BROKEN).x == 0 && along(&w, BROKEN) == 0 && near(at(&w, BROKEN).y, 0.08f, 0.002f) && flags(&w, BROKEN) == BELOW);
    // A radius under 0 is none, the skin around the capsule's line; a capsule shorter than it's wide is a ball
    PURR_CHECK(near(at(&w, NO_RADIUS).x, 6, 1e-4f) && near(at(&w, NO_RADIUS).y, 0.08f, 0.002f));
    PURR_CHECK(near(at(&w, SHORT).x, 6, 1e-4f) && near(at(&w, SHORT).y, 0.08f, 0.002f));
    // SimpleMove: straight down as gravity takes it, for 27 ticks, and then along x at full speed
    PURR_CHECK(dropping && near(at(&w, SIMPLE).x, 3.3f, 1e-4f) && near(at(&w, SIMPLE).y, 0.08f, 0.002f) && flags(&w, SIMPLE) == BELOW);
    // ...and off the ledge on along x, though it asks to go back: at the wall that hangs there, falling
    PURR_CHECK(near(at(&w, AIRBORNE).x, 3.9f - 0.5f - 0.08f, 0.003f) && at(&w, AIRBORNE).y < 5 && at(&w, AIRBORNE).y > 2.6f && flags(&w, AIRBORNE) == SIDES);
    // Off, it isn't moved and touches nothing; letting bodies through, it stands on the floor as any does
    PURR_CHECK(at(&w, OFF).x == 0 && at(&w, OFF).y == 0.08f && flags(&w, OFF) == 0);
    PURR_CHECK(near(at(&w, THROUGH).y, 0.08f, 0.002f) && flags(&w, THROUGH) == BELOW);
    PURR_CHECK(near(at(&w, STANDS).y, 0.08f, 0.002f) && flags(&w, STANDS) == BELOW);
    // The kinematic box sent into the walker that stands has pushed it ahead of it: its face is at -0.5 from tick 69
    tick_to(&w, 75);
    said(&w, PUSHED, " (pushed)");
    PURR_CHECK(near(at(&w, PUSHED).x, -0.5f - 0.5f - 0.08f, 0.01f) && near(at(&w, PUSHED).y, 0.08f, 0.002f));
    // Past the wall's foot and still in the air, it goes on at the speed it left the ledge with
    tick_to(&w, 85);
    said(&w, AIRBORNE, " (off the high ledge)");
    PURR_CHECK(at(&w, AIRBORNE).x > 4.2f && flags(&w, AIRBORNE) == 0 && purr_get_Box3D_CharacterController(&w, walker(&w, AIRBORNE)).velocity.x > 5.99f);
    tick_to(&w, 90);
    PURR_CHECK(near(at(&w, GENTLE).x, 9, 1e-4f) && near(at(&w, GENTLE).y, 2.5946f, 0.003f));
    // The boxes dropped: through the walker that's off and the one that lets bodies through, to the floor; on the head
    // of the one that stands, its top 2.08 up, which it doesn't move
    for (int lane = OFF; lane <= STANDS; lane++)
        printf("    tick 90, the box on walker %d: (%.4f, %.4f, %.4f)\n", lane, (double)dropped(&w, lane).x, (double)dropped(&w, lane).y,
               (double)dropped(&w, lane).z);
    PURR_CHECK(near(dropped(&w, OFF).y, 0.5f, 0.01f) && near(dropped(&w, THROUGH).y, 0.5f, 0.01f));
    PURR_CHECK(near(dropped(&w, STANDS).y, 2.08f + 0.5f, 0.01f) && near(at(&w, STANDS).y, 0.08f, 0.002f));
    purr_world_free(&w);
}

// The same ticks from a snapshot: the same hashes, with what the package kept and without
PURR_TEST(box3d_mover_snapshot_replay)
{
    enum { TICKS = 120 };
    static uint64_t went[TICKS];
    purr_world w = {0}, saved = {0};
    start(&w);
    ticks(&w, 3);
    purr_world_copy(&saved, &w);
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[i], sizeof went[i]);
    }
    printf("    the walkers' %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == MOVER_HASH);
    for (int round = 0; round < 2; round++) {
        b3t_keep(round == 0);
        purr_world b = {0};
        purr_world_copy(&b, &saved);
        for (int i = 0; i < TICKS; i++) {
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    b3t_keep(true);
    purr_world_free(&saved);
    purr_world_free(&w);
}

#ifdef BOX3D_TEST_JOBS
// The same ticks with the walkers moved on the tick's threads, many at once, and the steps shared out: each tick's
// hash is one thread's, and the ticks hash to the pin
PURR_TEST(box3d_mover_on_threads)
{
    enum { TICKS = 120 };
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world a = {0}, b = {0};
    start(&a);
    purr_world_init(&b, 1.0f / 60.0f);
    b3t_share_from(2);
    uint64_t sequence = 0;
    for (int i = -3; i < TICKS; i++) { // The pin's ticks are from the 4th
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        const uint64_t hash = purr_world_hash(&b);
        if (purr_world_hash(&a) != hash) printf("    tick %d came out different\n", i + 3);
        PURR_REQUIRE(purr_world_hash(&a) == hash);
        if (i >= 0) sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    PURR_CHECK(sequence == MOVER_HASH);
    b3t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
