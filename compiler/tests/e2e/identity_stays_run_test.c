// Unity's Stay messages in a game written in C# (compiler/csharp/tests/identity-stays, whose lowered Purr this is), run
// with the Box3D package a tick at a time, each class's counts read after every tick and held to what Unity's PhysX
// sends (measured on 6000.3.27f1, unity/Physics' StaysMeasured): OnCollisionStay every tick after the tick of its
// OnCollisionEnter while the body is awake, once a pair of colliders, none on the tick of its OnCollisionExit, and
// again when a sleeping body is woken, with no Enter; OnTriggerStay every tick from the tick of its OnTriggerEnter,
// asleep or not, none from the tick of its OnTriggerExit; a class's method once a pair however many classes on the
// entity hear it. The package's gravity is 10 meters a second each second, its ticks 50 a second.

#include <stddef.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                                     \
    static purr_entity find_##type(void)                                               \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (purr_has_##type(&world, e)) return e;                                  \
        }                                                                              \
        return (purr_entity){0};                                                       \
    }
FIND(Crate)
FIND(Nudged)
FIND(Pair)
FIND(Zone)
FIND(Chimes_Hum)
FIND(Ball)
FIND(Floor)
FIND(Passer)

#define TICKS 400
#define WAKE 250 // The tick after which the test throws the crate up and pushes the nudged one

// What each counted after each tick, and whether its body was asleep
typedef struct Seen {
    int crateEnters, crateStays, crateExits, nudgedEnters, nudgedStays, pairStays, pairOwn, zoneStays, zoneByBall, humStays;
    int ballTriggers, ballFloors, floorStays, passerEnters, passerStays, passerExits, cratePoints;
    bool crateOnFloor, crateAsleep, nudgedAsleep, pairAsleep, ballAsleep;
    float crateLowest, crateCame;
} Seen;

static Seen seen[TICKS + 1];

static bool asleep(const purr_entity e) { return purr_get_Box3D_Body(&world, e).asleep; }

static void wake(const purr_entity e, const purr_float3 velocity)
{
    Box3D_Body body = purr_get_Box3D_Body(&world, e);
    body.velocity = velocity;
    body.asleep = false;
    purr_set_Box3D_Body(&world, e, body);
}

static void play(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    for (int t = 1; t <= TICKS; t++) {
        purr_world_tick(&world);
        const Crate c = purr_get_Crate(&world, find_Crate());
        const Nudged n = purr_get_Nudged(&world, find_Nudged());
        const Pair p = purr_get_Pair(&world, find_Pair());
        const Zone z = purr_get_Zone(&world, find_Zone());
        const Chimes_Hum h = purr_get_Chimes_Hum(&world, find_Chimes_Hum());
        const Ball b = purr_get_Ball(&world, find_Ball());
        const Floor f = purr_get_Floor(&world, find_Floor());
        const Passer s = purr_get_Passer(&world, find_Passer());
        seen[t] = (Seen){
            .crateEnters = c.enters, .crateStays = c.stays, .crateExits = c.exits, .nudgedEnters = n.enters, .nudgedStays = n.stays,
            .pairStays = p.stays, .pairOwn = p.own, .zoneStays = z.stays, .zoneByBall = z.byBall, .humStays = h.stays,
            .ballTriggers = b.triggers, .ballFloors = b.floors, .floorStays = f.stays, .passerEnters = s.enters,
            .passerStays = s.stays, .passerExits = s.exits, .cratePoints = c.points, .crateOnFloor = c.onFloor,
            .crateAsleep = asleep(find_Crate()), .nudgedAsleep = asleep(find_Nudged()), .pairAsleep = asleep(find_Pair()),
            .ballAsleep = asleep(find_Ball()), .crateLowest = c.lowest, .crateCame = c.came,
        };
        if (t == WAKE) {
            wake(find_Crate(), (purr_float3){0, 6, 0});
            wake(find_Nudged(), (purr_float3){1, 0, 0});
        }
    }
}

// The first tick a count was at least `n`, or 0
#define FIRST(field, n) first_at(offsetof(Seen, field), n)
static int first_at(const size_t at, const int n)
{
    for (int t = 1; t <= TICKS; t++)
        if (*(const int *)((const char *)&seen[t] + at) >= n) return t;
    return 0;
}

#define GROWN(field, t) (seen[t].field - seen[(t) - 1].field)

static bool same(const char *what, const int t, const int v, const int x)
{
    if (v == x) return true;
    printf("    tick %d: %s is %d, not %d\n", t, what, v, x);
    return false;
}

// The crate: its Enter as it lands, no Stay that tick, then one a tick while it is awake, none once it sleeps; thrown
// up at tick 250, no Stay on the tick of its Exit nor in the air; a second Enter as it lands again, and its Stays after
PURR_TEST(identity_stays_run_a_collision_stays_while_awake)
{
    play();
    const int landed = FIRST(crateEnters, 1), left = FIRST(crateExits, 1), again = FIRST(crateEnters, 2);
    int slept = 0;
    for (int t = landed; t <= WAKE && !slept; t++)
        if (seen[t].crateAsleep) slept = t;
    printf("    the crate landed at tick %d, slept at %d, left the floor at %d and landed again at %d; %d Stays\n", landed, slept, left, again,
           seen[TICKS].crateStays);
    PURR_REQUIRE(landed > 1 && slept > landed && left > WAKE && again > left);
    bool ok = true;
    for (int t = 1; t <= TICKS && ok; t++) {
        // Touching: after the tick of an Enter, up to the tick of its Exit; awake: what the step left
        const bool touching = (t > landed && t < left) || t > again;
        ok = same("the crate's Stays that tick", t, GROWN(crateStays, t), touching && !seen[t].crateAsleep ? 1 : 0);
    }
    PURR_CHECK(ok);
    PURR_CHECK(seen[TICKS].crateEnters == 2 && seen[TICKS].crateExits == 1);
    // What the Collision hands it, read in its Stay: the floor, its points on the floor's top
    PURR_CHECK(seen[landed + 1].crateOnFloor);
    PURR_CHECK(seen[landed + 1].cratePoints >= 1 && seen[landed + 1].cratePoints <= 4);
    PURR_CHECK(seen[landed + 1].crateLowest > -0.1f && seen[landed + 1].crateLowest < 0.1f);
    purr_world_free(&world);
}

// The floor, a static collider, hears a Stay of each body resting on it while the body is awake: the crate's, the
// nudged crate's, the pair's two and the ball's, each counted as its body's own
PURR_TEST(identity_stays_run_a_static_collider_hears_what_rests_on_it)
{
    play();
    bool ok = true;
    for (int t = 2; t <= TICKS && ok; t++) {
        const int expected = GROWN(crateStays, t) + GROWN(nudgedStays, t) + GROWN(pairStays, t) + GROWN(ballFloors, t);
        ok = same("the floor's Stays that tick", t, GROWN(floorStays, t), expected);
    }
    PURR_CHECK(ok);
    PURR_CHECK(seen[TICKS].floorStays > 0);
    purr_world_free(&world);
}

// The nudged crate sleeps, and pushed along the floor it wakes: its Stays again with no Enter, until it sleeps again
PURR_TEST(identity_stays_run_a_woken_body_stays_again)
{
    play();
    const int before = seen[WAKE].nudgedStays;
    PURR_CHECK(seen[WAKE].nudgedAsleep);
    PURR_CHECK(same("the nudged crate's Stays the tick after the push", WAKE + 1, GROWN(nudgedStays, WAKE + 1), 1));
    PURR_CHECK(seen[TICKS].nudgedStays > before + 5);
    PURR_CHECK(same("the nudged crate's Enters", TICKS, seen[TICKS].nudgedEnters, 1));
    purr_world_free(&world);
}

// The pair: two Stays a tick while awake, one of each of its colliders (its own, and the part's)
PURR_TEST(identity_stays_run_a_stay_a_pair_of_colliders)
{
    play();
    bool ok = true;
    int awake = 0;
    for (int t = 2; t <= TICKS && ok; t++) {
        const int grown = GROWN(pairStays, t);
        ok = grown == 0 || same("the pair's Stays that tick", t, grown, 2);
        awake += grown > 0;
        if (grown > 0) ok = ok && same("the pair's Stays of its own box that tick", t, GROWN(pairOwn, t), 1);
    }
    PURR_CHECK(ok);
    PURR_CHECK(awake > 5);
    purr_world_free(&world);
}

// The zone and the ball in it: OnTriggerStay every tick from the first, the ball asleep or not; the zone's Zone and Hum
// once each a tick (two classes on one entity); the ball's Stay of the floor only while it is awake
PURR_TEST(identity_stays_run_a_trigger_stays_every_tick)
{
    play();
    bool ok = true, slept = false;
    for (int t = 1; t <= TICKS && ok; t++) {
        ok = same("the zone's Stays that tick", t, t == 1 ? seen[1].zoneStays : GROWN(zoneStays, t), 1)
             && same("the Hum's Stays that tick", t, t == 1 ? seen[1].humStays : GROWN(humStays, t), 1)
             && same("the ball's trigger Stays that tick", t, t == 1 ? seen[1].ballTriggers : GROWN(ballTriggers, t), 1);
        slept |= seen[t].ballAsleep;
        if (t > 1 && ok && GROWN(ballFloors, t) != 0) ok = same("the ball awake as it hears the floor's Stay", t, seen[t].ballAsleep, 0);
    }
    PURR_CHECK(ok);
    PURR_CHECK(slept);
    PURR_CHECK(seen[TICKS].zoneByBall == seen[TICKS].zoneStays);
    purr_world_free(&world);
}

// The passer through the second trigger: OnTriggerStay from the tick of its Enter to the tick before its Exit, none after
PURR_TEST(identity_stays_run_a_trigger_left_stays_no_more)
{
    play();
    const int in = FIRST(passerEnters, 1), out = FIRST(passerExits, 1);
    printf("    the passer came in at tick %d and left at %d, with %d Stays\n", in, out, seen[TICKS].passerStays);
    PURR_REQUIRE(in > 0 && out > in);
    bool ok = true;
    for (int t = 2; t <= TICKS && ok; t++)
        ok = same("the passer's Stays that tick", t, GROWN(passerStays, t), t >= in && t < out ? 1 : 0);
    PURR_CHECK(ok);
    PURR_CHECK(same("the passer's Stays", TICKS, seen[TICKS].passerStays, out - in));
    purr_world_free(&world);
}

// The world's hash after the run: the same twice, and the bits pinned (native here)
#define STAYS_HASH UINT64_C(0x5ae3a1965f1850e7)
PURR_TEST(identity_stays_run_the_world_hashes_the_same)
{
    uint64_t hashes[2];
    for (int run = 0; run < 2; run++) {
        play();
        hashes[run] = purr_world_hash(&world);
        purr_world_free(&world);
    }
    printf("    hash %016llx, again %016llx\n", (unsigned long long)hashes[0], (unsigned long long)hashes[1]);
    PURR_CHECK(hashes[0] == hashes[1]);
    PURR_CHECK(hashes[0] == STAYS_HASH);
}
