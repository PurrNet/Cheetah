// How fast a Rigidbody spins at most, in a game written in Unity's C# (compiler/csharp/tests/identity-top-spin, whose lowered Purr
// this is), with the Purr each package adds to a Unity project: its own maxAngularVelocity, Physics.defaultMaxAngularSpeed set as the
// game plays, and in 2D Physics2D.maxRotationSpeed. What each body may is what Unity 6000.0.85f2 answered to the same lines.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

enum { RATE = 50, TICKS = 12 };
#define PI 3.14159265f

static purr_world w;

static bool same(const char *what, const float got, const float want)
{
    if (got == want || fabsf(got - want) < 0.0005f * want) return true;
    printf("    %s is %g, not %g\n", what, (double)got, (double)want);
    return false;
}

static float spin_of(const purr_entity body)
{
    return purr_get_Box3D_Body(&w, body).angularVelocity.y;
}

PURR_TEST(unity_bodies_spin_no_faster_than_the_code_lets_them)
{
    purr_world_init(&w, 1.0f / RATE);
    Manager m = {0};
    Manager2D flat = {0};
    Spinner own = {0};
    purr_entity owner = {0};
    int ran = 0;
    for (int tick = 0; tick < TICKS + 4 && m.ticks < TICKS; tick++) {
        const float angle = flat.ticks ? purr_get_Box2D_Body(&w, flat.wheel).angle : 0;
        purr_world_tick(&w);
        for (uint32_t i = 0; i < w.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (purr_has_Manager(&w, e)) m = purr_get_Manager(&w, e);
            if (purr_has_Manager2D(&w, e)) flat = purr_get_Manager2D(&w, e);
            if (purr_has_Spinner(&w, e)) own = purr_get_Spinner(&w, e), owner = e;
        }
        if (m.ticks == 0) continue;
        ran++;
        // Each is told 400 radians a second in every tick, and the step slows it to its own
        PURR_CHECK(same("the placed one's spin", spin_of(m.placed), 50));
        PURR_CHECK(own.may == (own.ticks < 2 ? 50 : 4) && same("the one with a script", spin_of(owner), own.may));
        if (m.ticks > 1) PURR_CHECK(same("the first one's spin", spin_of(m.first), m.ticks < 6 ? 20 : m.ticks < 8 ? 3 : m.ticks < 10 ? 12 : 7));
        if (m.ticks > 4) PURR_CHECK(same("the second one's spin", spin_of(m.second), 30));
        // One with no limit turns a quarter of a turn a step, and no more
        if (m.ticks > 6) PURR_CHECK(same("the third one's spin", spin_of(m.third), m.ticks < 10 ? 25 : 0.5f * PI * RATE));
        if (flat.ticks < 2) continue;
        float turned = purr_get_Box2D_Body(&w, flat.wheel).angle - angle;
        if (turned < 0) turned += 2 * PI;
        // Box2D turns a body by less than its spin where that's much: 5% of a quarter of a turn
        const float asked = flat.ticks < 3 ? 90 : flat.ticks < 5 ? 10 : 0.0001f, turns = 4 * atanf(asked * PI / 180 / 4) * 180 / PI;
        PURR_CHECK(fabsf(turned * 180 / PI - turns) < 0.01f);
    }
    PURR_REQUIRE(ran == TICKS);
    PURR_CHECK(m.project == 50 && m.placedMay == 50);
    PURR_CHECK(m.firstAtOnce == 20 && m.firstMay == 20 && m.secondMay == 30 && m.thirdMay == 25);
    PURR_CHECK(m.own == 3 && m.scaled == 12 && m.turnedOver == 7 && m.endless > 1e38f);
    PURR_CHECK(flat.project == 360 && flat.tenth == 10 && flat.least == 0.0001f);
    purr_world_free(&w);
}
