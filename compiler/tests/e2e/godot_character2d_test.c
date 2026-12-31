// A Godot C# game's SimulatedCharacterBody2D.MoveAndSlide, run (godot_character2d.purr): it moves by its own shape, so it
// stands with its feet on the floor, stops with its side at a wall, goes up through a one-way ledge and lands on it, and
// meets only its mask's layers. It keeps a pixel from what it meets.

#include <stdbool.h>
#include <stdio.h>

#include "game.h"
#include "purr/math.h"
#include "purr_test.h"

static purr_world w;

static bool near(const float x, const float y)
{
    return purr_abs_f(x - y) < 1.0f;
}

// Two that start at one place `x`, 20 wide: apart by the `gap` they keep, one on each side of it, and on the floor, at `y`
static bool parted(const purr_float2 a, const purr_float2 b, const float x, const float y, const float gap)
{
    return purr_abs_f(purr_abs_f(a.x - b.x) - 20.0f - gap) < 0.1f && near(0.5f * (a.x + b.x), x) && purr_abs_f(a.y - y) < 0.1f && purr_abs_f(b.y - y) < 0.1f;
}

PURR_TEST(godot_csharp_character2d_moves_by_its_shape)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 180; i++) purr_world_tick(&w);
    const Answers a = w.Answers;
    printf("    walker %g, %g (ground %d, wall %d); jumper %g, %g, highest %g (ground %d); ghost y %g\n", (double)a.walker.x,
           (double)a.walker.y, a.walkerOnGround, a.walkerAtWall, (double)a.jumper.x, (double)a.jumper.y, (double)a.jumperHighest,
           a.jumperOnGround, (double)a.ghost.y);
    PURR_CHECK(near(a.walker.y, -1.0f));
    PURR_CHECK(near(a.walker.x, 289.0f));
    PURR_CHECK(a.walkerOnGround);
    PURR_CHECK(a.walkerAtWall);
    PURR_CHECK(a.jumperHighest < -95.0f);
    PURR_CHECK(near(a.jumper.y, -66.0f));
    PURR_CHECK(a.jumperOnGround);
    PURR_CHECK(a.airFloor == 0.0f); // As Godot's get_floor_normal: none in the air
    PURR_CHECK(a.ghost.y > 1000.0f);
    printf("    cart %g, its rider %g, %g, carried at %g; lift %g, %g, its rider %g, %g\n", (double)a.cart.x, (double)a.rider.x,
           (double)a.rider.y, (double)a.carried.x, (double)a.lift.x, (double)a.lift.y, (double)a.lifted.x, (double)a.lifted.y);
    // Each where it landed on what carries it, which takes it some ticks (it falls a pixel, the cart going 1 a tick)
    PURR_CHECK(a.cart.x > 2170.0f);
    PURR_CHECK(purr_abs_f(a.rider.x - a.cart.x) < 6.0f);
    PURR_CHECK(near(a.rider.y, -1.0f));
    PURR_CHECK(near(a.carried.x, 60.0f));
    PURR_CHECK(purr_abs_f(a.lifted.x - a.lift.x) < 6.0f);
    PURR_CHECK(purr_abs_f(a.lifted.y - (a.lift.y - 11.0f)) < 1.0f);
    // Floating: 45 ticks down to the floor, which is a wall to it, and 135 along it at the 150 pixels a second it goes;
    // one that goes at it more squarely than 15 degrees stays where it met it
    printf("    floating at %g, %g, on a wall %d times and a floor %d; squarely at %g, %g\n", (double)a.slanted.x,
           (double)a.slanted.y, a.walls, a.floors, (double)a.square.x, (double)a.square.y);
    PURR_CHECK(purr_abs_f(a.slanted.x - (5067.5f + 135.0f * 2.5f)) < 4.0f);
    PURR_CHECK(near(a.slanted.y, -1.0f) && near(a.square.y, -1.0f));
    PURR_CHECK(a.walls > 130 && a.walls < 140 && a.floors == 0);
    PURR_CHECK(near(a.square.x, 4909.0f));
    // Two that walk into each other from inside each other: apart by the pixel they keep, and still on the floor
    printf("    pressed together at %g, %g and %g, %g\n", (double)a.pressedLeft.x, (double)a.pressedLeft.y, (double)a.pressedRight.x,
           (double)a.pressedRight.y);
    PURR_CHECK(near(a.pressedLeft.x, -710.5f) && near(a.pressedRight.x, -689.5f));
    PURR_CHECK(near(a.pressedLeft.y, -1.0f) && near(a.pressedRight.y, -1.0f));
    printf("    from one place, boxes at %g, %g and %g, %g, circles at %g, %g and %g, %g\n", (double)a.twinA.x, (double)a.twinA.y,
           (double)a.twinB.x, (double)a.twinB.y, (double)a.roundA.x, (double)a.roundA.y, (double)a.roundB.x, (double)a.roundB.y);
    PURR_CHECK(parted(a.twinA, a.twinB, -800.0f, -1.0f, 1.0f));
    // Box2D's cast stops half a pixel short for a box and half a pixel in for a round shape, which so rests right on it and on another
    PURR_CHECK(parted(a.roundA, a.roundB, -600.0f, 0.0f, 0.0f));
    // Flush with a wall and walking into it: out to the pixel it keeps, and never in. Between two walls: in the middle
    printf("    flush at %g, %g, at most %g in; squeezed at %g, %g\n", (double)a.flush.x, (double)a.flush.y, (double)a.flushDeepest,
           (double)a.squeezed.x, (double)a.squeezed.y);
    PURR_CHECK(near(a.flush.x, 331.0f) && a.flushDeepest == 0.0f);
    PURR_CHECK(near(a.squeezed.x, 500.0f) && near(a.squeezed.y, -1.0f));
    PURR_CHECK(a.walkedOff.y > 100.0f && !a.walkedOffOnGround);
    printf("    put at a wall, %g, %g, at most %g in\n", (double)a.put.x, (double)a.put.y, (double)a.putDeepest);
    PURR_CHECK(near(a.put.x, 679.0f) && near(a.put.y, -1.0f) && a.putDeepest == 0.0f);
    purr_world_free(&w);
}
