// The physics' events in Unity's words in a game written in C# (compiler/csharp/tests/identity-touched, whose lowered
// Purr this is), run with the Box3D package: `[On<Events.Touched>] void OnTouched(Events.Touched t)` hears the package's Touched, its `other`
// a GameObject (a tag, a class, kept in a field and compared), its colliders Colliders (a body, compared with
// a contact's), its `relativeVelocity` and `contacts` worked out where read; `t.trigger` tells a trigger's touch from
// a solid one. A crate lands on the floor and a pebble on the crate, a ball falls through a coin's trigger, which
// pushes it along x, and lands. The package's gravity is 10 meters a second each second.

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
FIND(Crate)
FIND(Coin)
FIND(Ball)
FIND(Floor)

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

// Three seconds: the crate lands in its 36th tick or so, the ball in its 44th, and both are at rest long before the end
static void play(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    for (int i = 0; i < 150; i++) purr_world_tick(&world);
}

// The crate's two solid touches, the floor's and the pebble's, and no parting (nothing leaves it); the floor known by
// its tag and its class through `t.other`, counted on once, scenery (`t.collider.GetComponentInParent<PurrRigidbody>()` is none), and kept
// in a field the pebble's touch is compared with
PURR_TEST(identity_touched_run_other)
{
    play();
    Crate c = {0};
    Floor f = {0};
    PURR_REQUIRE(find_Crate(&c));
    PURR_REQUIRE(find_Floor(&f));
    PURR_CHECK(same("Crate.touches", c.touches, 2));
    PURR_CHECK(same("Crate.parted", c.parted, 0));
    PURR_CHECK(c.onGround);
    PURR_CHECK(same("Floor.landed", f.landed, 1));
    PURR_CHECK(c.scenery);
    PURR_CHECK(c.struckByAnother);
    purr_world_free(&world);
}

// Where the crate and the floor touch as the step that met them left them: on the floor's top, each point's normal
// from the floor towards the crate, of the crate's own collider (`t.thisCollider`); and the pebble's one point on the
// crate's top, pushing it down
PURR_TEST(identity_touched_run_contacts)
{
    play();
    Crate c = {0};
    PURR_REQUIRE(find_Crate(&c));
    printf("    the crate landed with %d points, normal (%g %g %g), the lowest at %g\n", (int)c.points, (double)c.normal.x,
           (double)c.normal.y, (double)c.normal.z, (double)c.lowest);
    PURR_CHECK(c.points >= 1 && c.points <= 4);
    PURR_CHECK(within("Crate.normal.y", c.normal.y, 0.999f, 1.001f));
    PURR_CHECK(within("Crate.normal.x", c.normal.x, -0.001f, 0.001f) && within("Crate.normal.z", c.normal.z, -0.001f, 0.001f));
    PURR_CHECK(within("Crate.lowest", c.lowest, -0.15f, 0.15f));
    PURR_CHECK(c.ownCollider);
    PURR_CHECK(same("Crate.struck", c.struck, 1));
    PURR_CHECK(within("Crate.strikeNormal.y", c.strikeNormal.y, -1.001f, -0.999f));
    purr_world_free(&world);
}

// How fast the floor came at what landed on it, as the tick began: up, as fast as each fell (the crate's bottom
// 2.5 meters, sqrt(2 * 10 * 2.5) = 7.07 meters a second; the ball's 3.75, 8.66), give or take a tick's fall
// (0.2 meters a second at 50 ticks a second)
PURR_TEST(identity_touched_run_relative_velocity)
{
    play();
    Crate c = {0};
    Ball b = {0};
    PURR_REQUIRE(find_Crate(&c));
    PURR_REQUIRE(find_Ball(&b));
    printf("    the floor came at the crate at (%g %g %g), at the ball at %g up\n", (double)c.came.x, (double)c.came.y,
           (double)c.came.z, (double)b.rise);
    PURR_CHECK(within("Crate.came.y", c.came.y, 6.85f, 7.3f));
    PURR_CHECK(within("Crate.came.x", c.came.x, -0.001f, 0.001f) && within("Crate.came.z", c.came.z, -0.001f, 0.001f));
    PURR_CHECK(within("Crate.speed", c.speed, c.came.y - 0.001f, c.came.y + 0.001f));
    PURR_CHECK(within("Ball.rise", b.rise, 8.45f, 8.9f));
    purr_world_free(&world);
}

// The ball through the coin's trigger: the coin hears it come in once (`t.trigger`), by its collider's tag and its
// object's class, and go once, and adds a meter a second along x to the ball's velocity through
// `t.collider.GetComponentInParent<PurrRigidbody>()`; the ball hears the trigger once and the floor once, at one point (read in a method
// the touch is handed to), the floor coming at it back along x as fast as the coin pushed it
PURR_TEST(identity_touched_run_trigger)
{
    play();
    Coin c = {0};
    Ball b = {0};
    PURR_REQUIRE(find_Coin(&c));
    PURR_REQUIRE(find_Ball(&b));
    printf("    the floor came at the ball %g back along x\n", (double)b.drift);
    PURR_CHECK(same("Coin.entered", c.entered, 1));
    PURR_CHECK(same("Coin.left", c.left, 1));
    PURR_CHECK(same("Coin.byPlayer", c.byPlayer, 1));
    PURR_CHECK(c.byBall);
    PURR_CHECK(same("Ball.coins", b.coins, 1));
    PURR_CHECK(same("Ball.landings", b.landings, 1));
    PURR_CHECK(same("Ball.points", b.points, 1));
    PURR_CHECK(within("Ball.drift", b.drift, 0.999f, 1.001f));
    purr_world_free(&world);
}
