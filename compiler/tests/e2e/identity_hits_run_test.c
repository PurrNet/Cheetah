// A script on a child collider's object in a game written in C# (compiler/csharp/tests/identity-hits, whose lowered
// Purr this is), run with the Box3D package, the glue unity.json adds such a game ("partsSource") and what the bake
// writes on its parts (e2e/identity_hits_marks.purr): as Unity's PhysX sends a trigger's messages to the collider's
// object as well as the PurrRigidbody's, and a collision's to the PurrRigidbody's alone. A Hitbox,
// a trigger under a carrier, takes 10 from the ball that falls through it; a GroundSensor, a trigger under a walker,
// counts its landings and how fast it came down; a solid Feet hears neither a Zone's trigger nor its landing. The
// package's gravity is 10 meters a second each second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                                     \
    static bool find_##type(type *out)                                                 \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (!purr_has_##type(&world, e)) continue;                                 \
            *out = purr_get_##type(&world, e);                                         \
            return true;                                                               \
        }                                                                              \
        return false;                                                                  \
    }
FIND(Hitbox)
FIND(Health)
FIND(Carrier)
FIND(GroundSensor)
FIND(Walker)
FIND(Feet)

static bool same(const char *what, const int v, const int x)
{
    if (v == x) return true;
    printf("    %s is %d, not %d\n", what, v, x);
    return false;
}

static bool within(const char *what, const float v, const float low, const float high)
{
    if (v >= low && v <= high) return true;
    printf("    %s is %.7g, not between %g and %g\n", what, v, low, high);
    return false;
}

// Four seconds: the ball goes through the hitbox by its 40th tick, the walker lands by its 30th, is thrown up on its
// 80th and lands again by its 150th, and the second walker's feet are through the zone and on the floor by the 60th
static void play(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    for (int i = 0; i < 200; i++) purr_world_tick(&world);
}

// The hitbox hears the ball once each way, and takes 10 from its Health; the carrier hears its child's trigger too
PURR_TEST(identity_hits_run_hitbox_damages)
{
    play();
    Hitbox h = {0};
    Health health = {0};
    Carrier c = {0};
    PURR_REQUIRE(find_Hitbox(&h));
    PURR_REQUIRE(find_Health(&health));
    PURR_REQUIRE(find_Carrier(&c));
    PURR_CHECK(same("Hitbox.entered", h.entered, 1));
    PURR_CHECK(same("Hitbox.left", h.left, 1));
    PURR_CHECK(same("Health.hp", health.hp, 90));
    PURR_CHECK(same("Carrier.sensed", c.sensed, 1));
    purr_world_free(&world);
}

// The ground sensor counts two landings and one leaving, and stands on the ground at the end; how fast it came down is
// its walker's body's speed against the floor's (a part has no body of its own: none, before parts were heard). The
// walker hears its own box land twice, and its sensor's trigger twice
PURR_TEST(identity_hits_run_sensor_counts)
{
    play();
    GroundSensor s = {0};
    Walker w = {0};
    PURR_REQUIRE(find_GroundSensor(&s));
    PURR_REQUIRE(find_Walker(&w));
    PURR_CHECK(same("GroundSensor.landings", s.landings, 2));
    PURR_CHECK(same("GroundSensor.touching", s.touching, 1));
    PURR_CHECK(s.grounded);
    PURR_CHECK(within("GroundSensor.landingSpeed", s.landingSpeed, 4, 7));
    PURR_CHECK(same("Walker.sensed", w.sensed, 2));
    PURR_CHECK(same("Walker.landings", w.landings, 2));
    purr_world_free(&world);
}

// A solid child's script hears nothing: not the zone's trigger it falls through, nor its landing on the floor
PURR_TEST(identity_hits_run_feet_hear_nothing)
{
    play();
    Feet f = {0};
    PURR_REQUIRE(find_Feet(&f));
    PURR_CHECK(same("Feet.triggers", f.triggers, 0));
    PURR_CHECK(same("Feet.exits", f.exits, 0));
    PURR_CHECK(same("Feet.collisions", f.collisions, 0));
    purr_world_free(&world);
}

// The match's hash at the end, the same on every machine (determinism; a change here is a change of what is heard)
PURR_TEST(identity_hits_run_hash)
{
    play();
    printf("    hash %016llx\n", (unsigned long long)purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&world) == 0xd3d704673395cd3full);
    purr_world_free(&world);
}
