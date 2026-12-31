// How much a floor slows a ball that bounces on it with friction (bounces.purr): by its friction for the whole bounce, what
// throws the ball back up as much as what stops it, as in Unity and Godot. It turns by as much as that slowed it, and one
// that comes slowly enough rolls. What a hit past the fastest a body turns gives is spin_test.c's.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "bounces.h"
#include "purr_test.h"

enum { CASES = 5, CROWD = 48, TICKS = 80 };

static const float FRICTION = 0.4f, BOUNCE = 0.6f, QUARTER = 0.78539816f;

typedef struct ball {
    Box2D_Body before, after; // The step that threw it back up
    bool bounced;
} ball;

static bool near(const float a, const float b, const float by) { return fabsf(a - b) <= by; }

static void follow(purr_world *w, const purr_entity entity, ball *b)
{
    if (b->bounced) return;
    const Box2D_Body now = purr_get_Box2D_Body(w, entity);
    b->bounced = b->before.velocity.y < 0 && now.velocity.y > 0;
    *(b->bounced ? &b->after : &b->before) = now;
}

static bool slowed(const char *name, const int rate, const ball *b, const Throw *thrown)
{
    const float lost = b->before.velocity.x - b->after.velocity.x, spin = -b->after.spin;
    const float most = FRICTION * (1 + BOUNCE) * -b->before.velocity.y;
    // What slowed it turned it, about a ball's inertia of 1/2 m r^2
    const float turned = fminf(lost / (0.5f * thrown->radius) - thrown->spin, QUARTER * (float)rate);
    bool right = b->bounced;
    if (thrown->friction == 0) {
        right = right && near(lost, 0, 0.01f) && near(spin, 0, 0.01f);
    } else if (thrown->velocity.x < 5) {
        // Slow enough for the floor to grip: it leaves rolling, with 2/3 of its speed
        right = right && near(b->after.velocity.x, 2.0f / 3 * 3, 0.1f) && near(spin * thrown->radius, b->after.velocity.x, 0.1f);
    } else {
        right = right && near(lost, most, 0.05f * most) && near(spin, turned, 0.08f * turned);
    }
    if (!right)
        printf("    %s at %d: came down at %g and left at %g, slowed by %g and not %g, turning at %g and not %g\n", name, rate, (double)b->before.velocity.y,
            (double)b->after.velocity.y, (double)lost, (double)most, (double)spin, (double)turned);
    return right;
}

static void play(const int rate)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / (float)rate);
    static ball thrown[CASES], crowd[CROWD];
    for (int i = 0; i < CASES; i++) thrown[i] = (ball){0};
    for (int i = 0; i < CROWD; i++) crowd[i] = (ball){0};
    for (int tick = 1; tick <= TICKS; tick++) {
        purr_world_tick(&w);
        for (int i = 0; i < CASES; i++) follow(&w, *(const purr_entity *)purr_list_at(w.Balls.thrown, i, sizeof(purr_entity)), &thrown[i]);
        for (int i = 0; i < CROWD; i++) follow(&w, *(const purr_entity *)purr_list_at(w.Balls.crowd, i, sizeof(purr_entity)), &crowd[i]);
    }
    static const char *const names[CASES] = {"fast", "slow", "smooth", "turned back", "gripped"};
    for (int i = 0; i < CASES; i++) {
        const Throw its = purr_get_Thrown(&w, *(const purr_entity *)purr_list_at(w.Balls.thrown, i, sizeof(purr_entity))).its;
        PURR_CHECK(slowed(names[i], rate, &thrown[i], &its));
    }
    int wrong = 0;
    for (int i = 0; i < CROWD && wrong == 0; i++) {
        const Throw its = purr_get_Thrown(&w, *(const purr_entity *)purr_list_at(w.Balls.crowd, i, sizeof(purr_entity))).its;
        wrong += !slowed("in a crowd", rate, &crowd[i], &its);
    }
    PURR_CHECK(wrong == 0);
    purr_world_free(&w);
}

PURR_TEST(box2d_a_floor_slows_a_ball_for_the_whole_bounce_at_50) { play(50); }
PURR_TEST(box2d_a_floor_slows_a_ball_for_the_whole_bounce_at_60) { play(60); }
PURR_TEST(box2d_a_floor_slows_a_ball_for_the_whole_bounce_at_100) { play(100); }
