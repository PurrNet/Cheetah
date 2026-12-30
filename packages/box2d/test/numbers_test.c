// Nothing code writes into a body, a target, a weight or the world's settings ends the program (numbers.inc and
// box2d/CHANGES.md, A body a step can't move): a number that isn't one is refused and said, and what a step can't move
// stays where it was. The same comes out of it every time, and from a snapshot of it.

#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "numbers.h"
#include "purr/debug.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_faults_stop(bool stop);

static char lines[32][512];
static int line_count;
static void heard(const int kind, const char *text, const char *file, const int line)
{
    (void)file;
    (void)line;
    if (kind != PURR_DEBUG_ERROR || strncmp(text, "purr: Box2D:", 12) != 0) return;
    if (line_count < 32) snprintf(lines[line_count], sizeof lines[0], "%s", text);
    line_count++;
}
static bool said(const char *line)
{
    for (int i = 0; i < line_count && i < 32; i++) {
        if (strcmp(lines[i], line) == 0) return true;
    }
    printf("  never said: %s\n", line);
    for (int i = 0; i < line_count && i < 32; i++) printf("  said: %s\n", lines[i]);
    return false;
}

static void start(purr_world *w, const int ticks)
{
    b2t_forget();
    purr_world_init(w, 1.0f / 60.0f);
    for (int i = 0; i < ticks; i++) purr_world_tick(w);
}

static Box2D_Body body(purr_world *w, const purr_entity e) { return purr_get_Box2D_Body(w, e); }

// Whether every body is somewhere, at a speed
static bool all_numbers(purr_world *w)
{
    const purr_entity all[] = {w->Objects.car,  w->Objects.back, w->Objects.front, w->Objects.crate,
                               w->Objects.ball, w->Objects.lift, w->Objects.lamp,  w->Objects.spawned};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        if (!purr_has_Box2D_Body(w, all[i])) continue;
        const Box2D_Body b = body(w, all[i]);
        const float numbers[] = {b.position.x, b.position.y, b.angle, b.velocity.x, b.velocity.y, b.spin, b.impulse.x, b.turn};
        for (size_t k = 0; k < sizeof numbers / sizeof numbers[0]; k++) {
            if (!isfinite(numbers[k])) return false;
        }
    }
    return true;
}

typedef struct place {
    const char *name;
    size_t at; // In a Box2D_Body
} place;
#define PLACE(name) {#name, offsetof(Box2D_Body, name)}
static const place places[] = {
    PLACE(position.x), PLACE(position.y), PLACE(angle),        PLACE(velocity.x),    PLACE(velocity.y),     PLACE(spin),
    PLACE(impulse.x),  PLACE(impulse.y),  PLACE(turn),         PLACE(gravityScale), PLACE(linearDamping), PLACE(angularDamping), PLACE(sleepSpeed),
};
enum { PLACES = sizeof places / sizeof places[0] };

static const float odd[] = {NAN,    INFINITY, -INFINITY, FLT_MAX, -FLT_MAX, 1e30f, -1e30f, 1e20f, 1e13f, 1e12f,
                            -1e12f, 1e9f,     1e7f,      1e6f,    1e4f,     -1,    0,      1e-30f, FLT_TRUE_MIN};
enum { ODD = sizeof odd / sizeof odd[0] };

// A few ticks more, from here and from a snapshot of here, which come out the same
static bool goes_on(purr_world *w)
{
    for (int i = 0; i < 4; i++) {
        purr_world_tick(w);
        if (!all_numbers(w)) return false;
    }
    purr_world again = {0};
    purr_world_copy(&again, w);
    for (int i = 0; i < 4; i++) {
        purr_world_tick(w);
        if (!all_numbers(w)) return false;
    }
    b2t_forget();
    for (int i = 0; i < 4; i++) purr_world_tick(&again);
    const bool same = purr_world_hash(w) == purr_world_hash(&again);
    purr_world_free(&again);
    return same;
}

PURR_TEST(no_number_in_a_body_ends_the_program)
{
    purr_debug_log_to(heard);
    b2t_check(true, true);
    for (int on = 0; on < 5; on++) {
        for (size_t k = 0; k < PLACES; k++) {
            for (size_t v = 0; v < ODD; v++) {
                purr_world w = {0};
                start(&w, 3);
                const purr_entity whose[] = {w.Objects.car, w.Objects.back, w.Objects.ball, w.Objects.lift, w.Objects.lamp};
                Box2D_Body b = body(&w, whose[on]);
                memcpy((char *)&b + places[k].at, &odd[v], sizeof(float));
                purr_set_Box2D_Body(&w, whose[on], b);
                const bool fine = goes_on(&w);
                if (!fine) printf("  %s of %d set to %g\n", places[k].name, on, (double)odd[v]);
                PURR_CHECK(fine);
                purr_world_free(&w);
            }
        }
    }
    purr_debug_log_to(NULL);
}

PURR_TEST(no_number_a_body_is_spawned_with_ends_the_program)
{
    purr_debug_log_to(heard);
    b2t_check(true, true);
    for (size_t k = 0; k < PLACES; k++) {
        for (size_t v = 0; v < ODD; v++) {
            purr_world w = {0};
            start(&w, 3);
            w.Request.spawn = true;
            purr_world_tick(&w);
            Box2D_Body b = body(&w, w.Objects.spawned);
            PURR_REQUIRE(b.id == 0); // Before its first step
            memcpy((char *)&b + places[k].at, &odd[v], sizeof(float));
            purr_set_Box2D_Body(&w, w.Objects.spawned, b);
            const bool fine = goes_on(&w);
            if (!fine) printf("  %s of a new one set to %g\n", places[k].name, (double)odd[v]);
            PURR_CHECK(fine && purr_has_Box2D_Body(&w, w.Objects.spawned));
            purr_world_free(&w);
        }
    }
    purr_debug_log_to(NULL);
}

PURR_TEST(no_number_in_the_worlds_settings_ends_the_program)
{
    purr_debug_log_to(heard);
    b2t_check(true, true);
    for (int k = 0; k < 11; k++) {
        for (size_t v = 0; v < ODD; v++) {
            purr_world w = {0};
            start(&w, 3);
            Box2D_Weight weight = purr_get_Box2D_Weight(&w, w.Objects.crate);
            Box2D_Target target = purr_get_Box2D_Target(&w, w.Objects.crate);
            float *const settings[] = {&w.Box2D_Physics.gravity.x,    &w.Box2D_Physics.gravity.y,   &w.Box2D_Physics.contactStiffness,
                                       &w.Box2D_Physics.contactDamping, &w.Box2D_Physics.contactSpeed, &w.Box2D_Physics.bounceSpeed,
                                       &w.Box2D_Physics.hitSpeed,       &weight.mass,                  &weight.inertia,
                                       &target.position.x,              &target.angle};
            *settings[k] = odd[v];
            target.moves = k == 9;
            target.turns = k == 10;
            purr_set_Box2D_Weight(&w, w.Objects.crate, weight);
            purr_set_Box2D_Target(&w, w.Objects.crate, target);
            purr_set_Box2D_Target(&w, w.Objects.lift, target);
            const bool fine = goes_on(&w);
            if (!fine) printf("  setting %d is %g\n", k, (double)odd[v]);
            PURR_CHECK(fine);
            purr_world_free(&w);
        }
    }
    static const int32_t substeps[] = {0, -1, INT32_MIN, 1, 64, INT32_MAX};
    for (size_t v = 0; v < sizeof substeps / sizeof substeps[0]; v++) {
        purr_world w = {0};
        start(&w, 3);
        w.Box2D_Physics.substeps = substeps[v];
        PURR_CHECK(goes_on(&w));
        purr_world_free(&w);
    }
    purr_debug_log_to(NULL);
}

// Each number that isn't one is said, with whose it is and what became of it
PURR_TEST(a_number_that_isnt_one_is_said)
{
    purr_debug_log_to(heard);
    static const struct {
        size_t at;
        float value;
        const char *said;
    } wrong[] = {
        {offsetof(Box2D_Body, position.x), NAN, "is NaN, so it stays where it was. Set it to a finite number"},
        {offsetof(Box2D_Body, velocity.y), -INFINITY, "is -infinite, so it goes on as it went. Set it to a finite number"},
        {offsetof(Box2D_Body, impulse.x), 1e30f, "is 1e+30, so it isn't pushed. Set it to a number within 1e+12 of 0"},
    };
    static const char *const what[] = {"position", "velocity", "impulse"};
    for (size_t k = 0; k < sizeof wrong / sizeof wrong[0]; k++) {
        purr_world w = {0};
        start(&w, 3);
        char line[256];
        Box2D_Body b = body(&w, w.Objects.ball);
        snprintf(line, sizeof line, "purr: Box2D: the %s of Ball at (%g, %g) %s", what[k], (double)b.position.x, (double)b.position.y, wrong[k].said);
        memcpy((char *)&b + wrong[k].at, &wrong[k].value, sizeof(float));
        purr_set_Box2D_Body(&w, w.Objects.ball, b);
        line_count = 0;
        purr_world_tick(&w);
        PURR_CHECK(said(line));
        // ...and nothing of a number that's one
        line_count = 0;
        purr_world_tick(&w);
        PURR_CHECK(line_count == 0);
        purr_world_free(&w);
    }
    purr_world w = {0};
    start(&w, 3);
    w.Box2D_Physics.gravity = (purr_float2){NAN, 0};
    line_count = 0;
    purr_world_tick(&w);
    PURR_CHECK(said("purr: Box2D: the gravity is NaN, so it stays as it was. Set it to a finite number"));
    purr_world_free(&w);
    purr_debug_log_to(NULL);
}

// A shape almost without a size, or of a density that's almost none, gives its body no weight that's a number: it has none.
// What Box2D is sure of and isn't so by then is said, where it says so, and the match goes on
PURR_TEST(no_number_in_a_shape_ends_the_program)
{
    purr_debug_log_to(heard);
    b2t_check(true, true);
    b2t_faults_stop(false);
    static const struct {
        bool box;
        size_t at;
    } of[] = {{true, offsetof(Box2D_Box, size.x)}, {true, offsetof(Box2D_Box, offset.y)}, {true, offsetof(Box2D_Box, density)}, {true, offsetof(Box2D_Box, friction)},
              {false, offsetof(Box2D_Circle, radius)}, {false, offsetof(Box2D_Circle, density)}};
    line_count = 0;
    for (size_t k = 0; k < sizeof of / sizeof of[0]; k++) {
        for (size_t v = 0; v < ODD; v++) {
            purr_world w = {0};
            start(&w, 3);
            const purr_entity on = of[k].box ? w.Objects.crate : w.Objects.ball;
            if (of[k].box) {
                Box2D_Box s = purr_get_Box2D_Box(&w, on);
                memcpy((char *)&s + of[k].at, &odd[v], sizeof(float));
                purr_set_Box2D_Box(&w, on, s);
            } else {
                Box2D_Circle s = purr_get_Box2D_Circle(&w, on);
                memcpy((char *)&s + of[k].at, &odd[v], sizeof(float));
                purr_set_Box2D_Circle(&w, on, s);
            }
            const bool fine = goes_on(&w);
            if (!fine) printf("  number %d of a shape set to %g\n", (int)k, (double)odd[v]);
            PURR_CHECK(fine);
            purr_world_free(&w);
        }
    }
#ifndef NDEBUG // Where Box2D's assertions are
    bool told = false;
    for (int i = 0; i < line_count && i < 32; i++) {
        told = told || (strstr(lines[i], "purr: Box2D: a number got too large or too small to work with (area > FLT_EPSILON, geometry.c:") == lines[i] &&
                        strstr(lines[i], "), and the game goes on. Look for a body, a shape, a joint or a cast that's very large"));
    }
    PURR_CHECK(told);
#endif
    b2t_faults_stop(true);
    purr_debug_log_to(NULL);
}

// A capsule whose ends are in one place is a circle, wherever it's cast from: inside a box, Box2D takes none for a capsule
PURR_TEST(a_capsule_as_wide_as_tall_is_cast_from_inside_a_box)
{
    purr_world w = {0};
    start(&w, 3);
    w.Ask.on = true;
    w.Ask.radius = 0.5f;
    purr_world_tick(&w);
    PURR_CHECK(w.Ask.cast == 1 && w.Ask.over == 1); // The ground
    purr_world_free(&w);
}
