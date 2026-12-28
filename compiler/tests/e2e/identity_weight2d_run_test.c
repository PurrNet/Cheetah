// The package's PurrRigidbody2D.mass and inertia in simulated code, read and set, of an object's own body and of another's, in a
// game written in C# (compiler/csharp/tests/identity-weight2d, whose lowered Purr this is), run with the Box2D package.
// Each body is a box a meter across in no gravity, with the Weight the build would give it: what each class reads is
// Unity's numbers, in the tick it starts as after, and what it sets moves the
// body in that tick's step. 50 ticks a second.

#include <math.h>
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
FIND(Heavy2D)
FIND(Auto2D)
FIND(Weigher2D)

// The box with no class the Weigher2D weighs: the body at x 30
static purr_entity find_weighed(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Box2D_Body(&world, e) && fabsf(purr_get_Box2D_Body(&world, e).position.x - 30) < 0.5f) return e;
    }
    return (purr_entity){0};
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world); // The scene's Setup makes them
}

// Ticks until the Heavy2D has run `to` times
static void heavy_to(const int to)
{
    for (int i = 0; i < 100 && purr_get_Heavy2D(&world, find_Heavy2D()).ticks < to; i++) purr_world_tick(&world);
}

static bool near(const char *what, const float got, const float want, const float within)
{
    printf("    %s: %.9g\n", what, (double)got);
    if (fabsf(got - want) <= within) return true;
    printf("    ...not %.9g\n", (double)want);
    return false;
}

// Its first tick, before Box2D has its body, and its second: the Weight's mass, 4, and its box's inertia made as heavy,
// 4 times a sixth. Set to weigh 8 on its fifth: its inertia at once 8 sixths, and an impulse of (8, 0) in that tick
// moves it at 1 m/s, as Unity's divides it by the mass it has when it's pushed. Its inertia set to 2 on its tenth, a
// turn of 1 then turns it half a radian a second
PURR_TEST(identity_weight2d_run_its_own_weight)
{
    start();
    PURR_REQUIRE(purr_has_Heavy2D(&world, find_Heavy2D()));
    heavy_to(2);
    Heavy2D h = purr_get_Heavy2D(&world, find_Heavy2D());
    PURR_CHECK(near("its first mass", h.firstMass, 4, 0) && near("its first inertia", h.firstInertia, 4.0f / 6, 1e-6f));
    PURR_CHECK(near("its second mass", h.secondMass, 4, 0) && near("its second inertia", h.secondInertia, 4.0f / 6, 1e-6f));
    heavy_to(6);
    h = purr_get_Heavy2D(&world, find_Heavy2D());
    PURR_CHECK(near("its inertia once it weighs 8", h.heavierInertia, 8.0f / 6, 1e-6f));
    PURR_CHECK(near("its speed for an impulse of 8", h.velocity.x, 1, 1e-6f));
    heavy_to(11);
    h = purr_get_Heavy2D(&world, find_Heavy2D());
    PURR_CHECK(near("its spin for a turn of 1, of inertia 2", h.spin, 0.5f, 1e-5f));
    purr_world_free(&world);
}

// What it's set that Unity's makes another: a mass that isn't a number and an infinite inertia change nothing (8 and 2
// stay); -3 is 0.0001, two million a million, an inertia of 0 0.0001; a mass halved and an inertia doubled are. Its turn
// locked, its inertia set is still read; made Kinematic, its mass is, and its inertia is none
PURR_TEST(identity_weight2d_run_what_unity_makes_of_it)
{
    start();
    heavy_to(25);
    const Heavy2D h = purr_get_Heavy2D(&world, find_Heavy2D());
    PURR_CHECK(near("a mass that isn't a number", h.nanMass, 8, 0) && near("an infinite inertia", h.infiniteInertia, 2, 0));
    PURR_CHECK(near("a mass of -3", h.negativeMass, 0.0001f, 0) && near("one of two million", h.hugeMass, 1000000, 0));
    PURR_CHECK(near("an inertia of 0", h.zeroInertia, 0.0001f, 0));
    PURR_CHECK(near("8 halved", h.halvedMass, 4, 0) && near("2 doubled", h.doubledInertia, 4, 0));
    PURR_CHECK(near("its inertia, its turn locked", h.lockedInertia, 4, 0));
    PURR_CHECK(near("its mass, Kinematic", h.kinematicMass, 4, 0) && near("its inertia, Kinematic", h.kinematicInertia, 0, 0));
    purr_world_free(&world);
}

// A box of density 2 with Use Auto Mass weighs 2, before Box2D has it and after; a mass set changes nothing, an inertia
// set is kept
PURR_TEST(identity_weight2d_run_its_colliders_weight)
{
    start();
    heavy_to(4);
    const Auto2D a = purr_get_Auto2D(&world, find_Auto2D());
    PURR_CHECK(a.ticks >= 3);
    PURR_CHECK(near("its first mass", a.firstMass, 2, 1e-6f) && near("its mass, 99 set", a.laterMass, 2, 1e-6f));
    PURR_CHECK(near("its inertia, 3 set", a.laterInertia, 3, 0));
    purr_world_free(&world);
}

// Another object's body, through a collider's GetComponentInParent<PurrRigidbody2D>(): it weighs 2, and turns as a third; set to weigh 6 and
// turn as a half, it reads so, and a turn of 1 in that tick turns it 2 rad/s
PURR_TEST(identity_weight2d_run_anothers_weight)
{
    start();
    heavy_to(5);
    const Weigher2D w = purr_get_Weigher2D(&world, find_Weigher2D());
    PURR_CHECK(w.ticks >= 4);
    PURR_CHECK(near("its mass", w.otherMass, 2, 0) && near("its inertia", w.otherInertia, 2.0f / 6, 1e-6f));
    PURR_CHECK(near("its mass set", w.setMass, 6, 0) && near("its inertia set", w.setInertia, 0.5f, 0));
    const purr_entity weighed = find_weighed();
    PURR_REQUIRE(purr_has_Box2D_Body(&world, weighed));
    PURR_CHECK(near("its spin for a turn of 1", purr_get_Box2D_Body(&world, weighed).spin, 2, 1e-5f));
    purr_world_free(&world);
}

// Its mass set from its mass, inside a call, and its inertia and its damping from what the line before set, read by a
// second name of the same body
PURR_TEST(identity_weight2d_run_anothers_weight_from_itself)
{
    start();
    heavy_to(8);
    PURR_CHECK(purr_get_Weigher2D(&world, find_Weigher2D()).ticks >= 7);
    const purr_entity weighed = find_weighed();
    PURR_REQUIRE(purr_has_Box2D_Weight(&world, weighed));
    const Box2D_Weight weight = purr_get_Box2D_Weight(&world, weighed);
    PURR_CHECK(near("its mass, halved", weight.mass, 3, 0));
    PURR_CHECK(near("its inertia, its mass", weight.inertia, 3, 0));
    PURR_CHECK(near("its damping, its gravity", purr_get_Box2D_Body(&world, weighed).linearDamping, 0.5f, 0));
    purr_world_free(&world);
}
