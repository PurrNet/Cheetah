// Unity's 2D Stay messages in a game written in C# (compiler/csharp/tests/identity-stays2d, whose lowered Purr this
// is), run with the Box2D package a tick at a time, each class's counts read after every tick and held to what Unity's
// 2D physics sends (measured on 6000.3.27f1, unity/Physics2D's Stays2DMeasured): OnCollisionStay2D and OnTriggerStay2D
// alike every tick after the tick of their Enter while a body of the two is awake, once a pair of colliders, none on
// the tick of their Exit, and again when a sleeping body is woken, with no Enter; a class's method once a pair however
// many classes on the entity hear it. The package's gravity is 10 meters a second each second, its ticks 50 a second.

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
FIND(Hum)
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
    float crateLowest;
} Seen;

static Seen seen[TICKS + 1];

static bool asleep(const purr_entity e) { return purr_get_Box2D_Body(&world, e).asleep; }

static void wake(const purr_entity e, const purr_float2 velocity)
{
    Box2D_Body body = purr_get_Box2D_Body(&world, e);
    body.velocity = velocity;
    body.asleep = false;
    purr_set_Box2D_Body(&world, e, body);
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
        const Hum h = purr_get_Hum(&world, find_Hum());
        const Ball b = purr_get_Ball(&world, find_Ball());
        const Floor f = purr_get_Floor(&world, find_Floor());
        const Passer s = purr_get_Passer(&world, find_Passer());
        seen[t] = (Seen){
            .crateEnters = c.enters, .crateStays = c.stays, .crateExits = c.exits, .nudgedEnters = n.enters, .nudgedStays = n.stays,
            .pairStays = p.stays, .pairOwn = p.own, .zoneStays = z.stays, .zoneByBall = z.byBall, .humStays = h.stays,
            .ballTriggers = b.triggers, .ballFloors = b.floors, .floorStays = f.stays, .passerEnters = s.enters,
            .passerStays = s.stays, .passerExits = s.exits, .cratePoints = c.points, .crateOnFloor = c.onFloor,
            .crateAsleep = asleep(find_Crate()), .nudgedAsleep = asleep(find_Nudged()), .pairAsleep = asleep(find_Pair()),
            .ballAsleep = asleep(find_Ball()), .crateLowest = c.lowest,
        };
        if (t == WAKE) {
            wake(find_Crate(), (purr_float2){0, 6});
            wake(find_Nudged(), (purr_float2){1, 0});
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
PURR_TEST(identity_stays2d_run_a_collision_stays_while_awake)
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
        const bool touching = (t > landed && t < left) || t > again;
        ok = same("the crate's Stays that tick", t, GROWN(crateStays, t), touching && !seen[t].crateAsleep ? 1 : 0);
    }
    PURR_CHECK(ok);
    PURR_CHECK(seen[TICKS].crateEnters == 2 && seen[TICKS].crateExits == 1);
    PURR_CHECK(seen[landed + 1].crateOnFloor);
    PURR_CHECK(seen[landed + 1].cratePoints >= 1 && seen[landed + 1].cratePoints <= 2);
    PURR_CHECK(seen[landed + 1].crateLowest > -0.1f && seen[landed + 1].crateLowest < 0.1f);
    purr_world_free(&world);
}

// The floor, a static collider, hears a Stay of each body resting on it while the body is awake
PURR_TEST(identity_stays2d_run_a_static_collider_hears_what_rests_on_it)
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
PURR_TEST(identity_stays2d_run_a_woken_body_stays_again)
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
PURR_TEST(identity_stays2d_run_a_stay_a_pair_of_colliders)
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

// The zone and the ball in it: OnTriggerStay2D every tick after the first while the ball is awake, none once it
// sleeps (Unity 2D's, unlike PhysX's); the zone's Zone and Hum once each a tick (two classes on one entity)
PURR_TEST(identity_stays2d_run_a_trigger_stays_while_awake)
{
    play();
    bool ok = seen[1].zoneStays == 0 && seen[1].ballTriggers == 0;
    int slept = 0;
    for (int t = 2; t <= TICKS && ok; t++) {
        const int expected = seen[t].ballAsleep ? 0 : 1;
        if (seen[t].ballAsleep && !slept) slept = t;
        ok = same("the zone's Stays that tick", t, GROWN(zoneStays, t), expected)
             && same("the Hum's Stays that tick", t, GROWN(humStays, t), expected)
             && same("the ball's trigger Stays that tick", t, GROWN(ballTriggers, t), expected);
    }
    printf("    the ball slept at tick %d, after %d Stays of the zone\n", slept, seen[TICKS].zoneStays);
    PURR_CHECK(ok);
    PURR_CHECK(slept > 2);
    PURR_CHECK(seen[TICKS].zoneByBall == seen[TICKS].zoneStays);
    purr_world_free(&world);
}

// The passer through the second trigger: OnTriggerStay2D from the tick after its Enter to the tick before its Exit
PURR_TEST(identity_stays2d_run_a_trigger_left_stays_no_more)
{
    play();
    const int in = FIRST(passerEnters, 1), out = FIRST(passerExits, 1);
    printf("    the passer came in at tick %d and left at %d, with %d Stays\n", in, out, seen[TICKS].passerStays);
    PURR_REQUIRE(in > 0 && out > in);
    bool ok = true;
    for (int t = 2; t <= TICKS && ok; t++)
        ok = same("the passer's Stays that tick", t, GROWN(passerStays, t), t > in && t < out ? 1 : 0);
    PURR_CHECK(ok);
    PURR_CHECK(same("the passer's Stays", TICKS, seen[TICKS].passerStays, out - in - 1));
    purr_world_free(&world);
}

// The world's hash after the run: the same twice, and the bits pinned (native here)
#define STAYS2D_HASH UINT64_C(0x2aea0d96bb5c8338)
PURR_TEST(identity_stays2d_run_the_world_hashes_the_same)
{
    uint64_t hashes[2];
    for (int run = 0; run < 2; run++) {
        play();
        hashes[run] = purr_world_hash(&world);
        purr_world_free(&world);
    }
    printf("    hash %016llx, again %016llx\n", (unsigned long long)hashes[0], (unsigned long long)hashes[1]);
    PURR_CHECK(hashes[0] == hashes[1]);
    PURR_CHECK(hashes[0] == STAYS2D_HASH);
}
