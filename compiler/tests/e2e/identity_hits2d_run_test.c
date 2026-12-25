// A script on a child 2D collider's object in a game written in C# (compiler/csharp/tests/identity-hits2d, whose
// lowered Purr this is), run with the Box2D package, the glue unity.json adds such a game ("partsSource") and what the
// bake writes on its parts (e2e/identity_hits2d_marks.purr): as Unity's 2D physics sends a collision's and a trigger's
// messages to the collider's object as well as the PurrRigidbody2D's. A Hitbox, a
// trigger under a carrier, takes 10 from the ball that falls through it; Feet, a solid box under a walker, is grounded,
// counts its landings, and reads its walker's body's points and speed. The package's gravity is 10 meters a second
// each second.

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
// 80th and lands again by its 150th
static void play(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    for (int i = 0; i < 200; i++) purr_world_tick(&world);
}

// The hitbox hears the ball once each way, and takes 10 from its Health; the carrier hears its child's trigger too
PURR_TEST(identity_hits2d_run_hitbox_damages)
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

// The feet land twice and stand at the end, as the walker hears both landings; the first landing's Collision2D has its
// walker's body's points with the floor and its speed against it (a part has no body of its own: none of either,
// before parts were heard), and the landings were hard enough to be Hits
PURR_TEST(identity_hits2d_run_feet_count)
{
    play();
    Feet f = {0};
    Walker w = {0};
    PURR_REQUIRE(find_Feet(&f));
    PURR_REQUIRE(find_Walker(&w));
    PURR_CHECK(same("Feet.landings", f.landings, 2));
    PURR_CHECK(f.grounded);
    PURR_CHECK(same("Feet.points", f.points, 2));
    PURR_CHECK(within("Feet.speed", f.speed, 4, 7));
    PURR_CHECK(same("Feet.hits", f.hits, 2));
    PURR_CHECK(same("Walker.landings", w.landings, 2));
    purr_world_free(&world);
}

// The match's hash at the end, the same on every machine (determinism; a change here is a change of what is heard)
PURR_TEST(identity_hits2d_run_hash)
{
    play();
    printf("    hash %016llx\n", (unsigned long long)purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&world) == 0x3fd8f85563d1425dull);
    purr_world_free(&world);
}
