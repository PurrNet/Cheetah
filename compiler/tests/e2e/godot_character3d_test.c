// A Godot C# game's SimulatedCharacterBody3D, run (godot_character3d.purr): what moves or turns under one takes it along,
// and one that jumps off keeps that speed, as Godot's own does.

#include <stdbool.h>
#include <stdio.h>

#include "game.h"
#include "purr/math.h"
#include "purr_test.h"

static purr_world w;

#include "godot_bar_test.h"

static bool near(const float x, const float y)
{
    return purr_abs_f(x - y) < 0.05f;
}

PURR_TEST(godot_csharp_character3d_goes_with_what_it_stands_on)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    PURR_CHECK(w.Answers.recoveredOnFloor);
    PURR_CHECK(w.Answers.recovered.y > 0.99f && w.Answers.recovered.y < 1.01f);
    for (int i = 3; i < 115; i++) purr_world_tick(&w);
    Answers a = w.Answers;
    printf("    cart %g, its rider %g, %g, carried at %g; table %g, %g, its rider %g, %g, %g; on the ground %g, %g\n", (double)a.cart.x,
           (double)a.rider.x, (double)a.rider.y, (double)a.carried.x, (double)a.table.x, (double)a.table.y, (double)a.turned.x,
           (double)a.turned.y, (double)a.turned.z, (double)a.still.x, (double)a.still.y);
    printf("    carried into wall at %g, %g\n", (double)a.blocked.x, (double)a.blocked.y);
    PURR_CHECK(a.blocked.x > 500.52f && a.blocked.x <= 500.551f);
    PURR_CHECK(a.blocked.y < -2.6f && a.blocked.y > -2.9f);
    PURR_CHECK(a.cart.x > 103.5f);
    PURR_CHECK(purr_abs_f(a.rider.x - a.cart.x) < 0.2f);
    PURR_CHECK(near(a.rider.y, 1.0f));
    PURR_CHECK(near(a.carried.x, 2.0f));
    PURR_CHECK(near(a.still.x, 0.0f));
    PURR_CHECK(a.stillOnGround);
    printf("    past the ground at %g, a box on it at %g\n", (double)a.unmasked.y, (double)a.boxed.y);
    PURR_CHECK(a.unmasked.y < -5.0f);
    PURR_CHECK(near(a.boxed.y, 0.0f));
    // What its moves met: it stands at the rider a metre ahead of it, on the ground, and has both; 4 m to go between
    // walls at 6 m/s turns one back at ticks 20, 60 and 100
    printf("    walked to %g, met %d, a rider %d times at %g, going %g, %g; turned %d times, %g\n", (double)a.walker.x, a.met,
           a.riders, (double)a.steep, (double)a.real, (double)a.last, a.turns, (double)a.whole.x);
    PURR_CHECK(near(a.walker.x, -1.0f));
    PURR_CHECK(a.met == 2);
    PURR_CHECK(a.riders > 30);
    PURR_CHECK(near(a.steep, 1.5707964f));
    PURR_CHECK(purr_abs_f(a.real) < 0.2f && purr_abs_f(a.last) < 0.01f);
    PURR_CHECK(a.turns == 3);
    PURR_CHECK(purr_abs_f(a.whole.x - 0.1f) < 0.001f);
    // Floating: 45 ticks down to the ground, which is a wall to it, and 70 along it at the 5 m/s it goes, not the 3 it goes
    // along it; one that goes at it more squarely than 15 degrees stays where it met it
    printf("    floating at %g, %g, going %g, %g, on a wall %d times and a floor %d; squarely at %g, %g\n", (double)a.slanted.x,
           (double)a.slanted.y, (double)a.kept.x, (double)a.kept.y, a.walls, a.floors, (double)a.square.x, (double)a.square.y);
    PURR_CHECK(purr_abs_f(a.slanted.x - (402.25f + 70.0f * 5.0f / 60.0f)) < 0.15f);
    PURR_CHECK(near(a.slanted.y, 1.0f) && near(a.square.y, 1.0f));
    PURR_CHECK(a.kept.x == 3.0f && a.kept.y == -4.0f);
    PURR_CHECK(a.walls > 65 && a.walls < 75 && a.floors == 0);
    PURR_CHECK(near(a.square.x, 390.375f));
    // The table has turned more than a radian: its rider is as far from its middle as it was, and gone round with it
    const float x = a.turned.x - a.table.x;
    const float z = a.turned.z;
    PURR_CHECK(purr_abs_f(purr_sqrt_f(x * x + z * z) - 2.0f) < 0.1f);
    PURR_CHECK(x < 1.0f);
    PURR_CHECK(near(a.turned.y, a.table.y + 1.5f));

    // It jumps at 120, and is in the air at 140 with the cart's speed
    for (int i = 115; i < 140; i++) purr_world_tick(&w);
    a = w.Answers;
    printf("    in the air: cart %g, its rider %g, %g\n", (double)a.cart.x, (double)a.rider.x, (double)a.rider.y);
    PURR_CHECK(a.rider.y > 1.5f);
    PURR_CHECK(purr_abs_f(a.rider.x - a.cart.x) < 0.25f);
    purr_world_free(&w);
}
