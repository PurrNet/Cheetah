// A ball that bounces with friction (bounces.purr): it's turned the way the floor drags it, by as much as the floor
// slowed it, and held to the fastest a body turns from the next step on. The floor slows it by its friction for the whole
// bounce, as in Unity and Godot. Box3D's limit on how fast a body turns came between the two halves of its solving, and
// turned such a ball the other way once it would have been over the limit.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "bounces.h"
#include "purr_test.h"

enum { CASES = 7, CROWD = 48, TICKS = 80 };

static const float FRICTION = 0.4f, BOUNCE = 0.6f, QUARTER = 0.78539816f;

typedef struct ball {
    Box3D_Body before, after, later; // The step that threw it back up, and three on
    bool bounced;
} ball;

static bool near(const float a, const float b, const float by) { return fabsf(a - b) <= by; }

static void follow(purr_world *w, const purr_entity entity, ball *b, const int tick, int *at)
{
    const Box3D_Body now = purr_get_Box3D_Body(w, entity);
    if (!b->bounced) {
        if (b->before.velocity.y < 0 && now.velocity.y > 0) {
            b->bounced = true;
            b->after = now;
            *at = tick;
        } else {
            b->before = now;
        }
    } else if (tick == *at + 3) {
        b->later = now;
    }
}

// How fast it turns once it bounced: what slowed it turned it, about a ball's inertia of 2/5 m r^2
static bool turned(const char *name, const int rate, const ball *b, const Throw *thrown)
{
    const float limit = QUARTER * (float)rate, along = thrown->velocity.z < 0 ? -1.0f : 1.0f;
    const float lost = (b->before.velocity.z - b->after.velocity.z) * along, spin = b->after.angularVelocity.x * along;
    const float most = FRICTION * (1 + BOUNCE) * -b->before.velocity.y;
    const float free = lost / (0.4f * thrown->radius) + thrown->spin.x * along;
    const float kept = b->later.angularVelocity.x * along;
    bool right = b->bounced && near(kept, fminf(spin, limit), 0.01f);
    if (thrown->friction == 0) {
        right = right && near(lost, 0, 0.01f) && near(spin, 0, 0.01f);
    } else if (fabsf(thrown->velocity.z) < 5) {
        // Slow enough for the floor to grip: it leaves rolling, with 5/7 of its speed
        right = right && near(b->after.velocity.z * along, 5.0f / 7 * 3, 0.1f) && near(spin * thrown->radius, b->after.velocity.z * along, 0.1f);
    } else {
        right = right && near(lost, most, 0.05f * most) && spin >= 0.92f * fminf(free, limit) && spin <= 1.08f * free;
    }
    if (!right || getenv("SAY"))
        printf("    %s at %d: came at %.2f, left at %.2f, slowed by %.2f of %.2f, turns at %.2f of %.2f, then %.2f, %.2f at most\n", name, rate, (double)b->before.velocity.y,
            (double)b->after.velocity.y, (double)lost, (double)most, (double)spin, (double)free, (double)kept, (double)limit);
    return right;
}

static void play(const int rate)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / (float)rate);
    static ball thrown[CASES], crowd[CROWD];
    int when[CASES + CROWD] = {0};
    for (int i = 0; i < CASES; i++) thrown[i] = (ball){0};
    for (int i = 0; i < CROWD; i++) crowd[i] = (ball){0};
    for (int tick = 1; tick <= TICKS; tick++) {
        purr_world_tick(&w);
        for (int i = 0; i < CASES; i++) follow(&w, *(const purr_entity *)purr_list_at(w.Balls.thrown, i, sizeof(purr_entity)), &thrown[i], tick, &when[i]);
        for (int i = 0; i < CROWD; i++) follow(&w, *(const purr_entity *)purr_list_at(w.Balls.crowd, i, sizeof(purr_entity)), &crowd[i], tick, &when[CASES + i]);
    }
    static const char *const names[CASES] = {"fast", "slow", "large", "smooth", "backwards", "turned back", "gripped"};
    for (int i = 0; i < CASES; i++) {
        const Throw its = purr_get_Thrown(&w, *(const purr_entity *)purr_list_at(w.Balls.thrown, i, sizeof(purr_entity))).its;
        PURR_CHECK(turned(names[i], rate, &thrown[i], &its));
    }
    int wrong = 0;
    for (int i = 0; i < CROWD && wrong == 0; i++) {
        const Throw its = purr_get_Thrown(&w, *(const purr_entity *)purr_list_at(w.Balls.crowd, i, sizeof(purr_entity))).its;
        wrong += !turned("in a crowd", rate, &crowd[i], &its);
    }
    PURR_CHECK(wrong == 0);
    // One that was given more than a body may have is held to that, and keeps it
    PURR_CHECK(near(purr_get_Box3D_Body(&w, w.Balls.top).angularVelocity.y, QUARTER * (float)rate, 0.001f));
    purr_world_free(&w);
}

PURR_TEST(box3d_a_bounce_turns_a_ball_the_way_it_is_dragged_at_50) { play(50); }
PURR_TEST(box3d_a_bounce_turns_a_ball_the_way_it_is_dragged_at_60) { play(60); }
PURR_TEST(box3d_a_bounce_turns_a_ball_the_way_it_is_dragged_at_100) { play(100); }
