// Linear and Angular Damp as Godot has them (damping.purr, Physics.dampFirst): what a body has is damped once a step, an
// impulse with it, and what gravity and forces add in the step isn't. For each damping what Godot 4.7.2 did with a box of a
// kilogram, by both of its 3D engines, at 60 ticks a second. Its 2D bodies did the same, a meter 100 pixels.
// With C's worlds made anew from the match's before every tick too

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "damping.h"
#include "purr_test.h"

// bridge.c of each
void b3t_forget(void);
void b3t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_check(bool on, bool whenever);

// `tick`: how many steps it has had since it was first pushed. How fast it falls; pushed by 3 newtons and by 0.5 newton
// meters, how fast it goes and how far it has turned; and kicked by as much at once, or its speeds set, the same two
static const struct { float damping; int tick; float falls, forced, forced_turn, kicked, kicked_turn; } godot[] = {
    {2, 1, 0.16333f, 0.05000f, 0.00083f, 2.90000f, 0.04833f},
    {2, 2, 0.32122f, 0.09833f, 0.00247f, 2.80333f, 0.09506f},
    {2, 5, 0.76401f, 0.23388f, 0.01196f, 2.53224f, 0.22608f},
    {2, 20, 2.41268f, 0.73858f, 0.14302f, 1.52285f, 0.71396f},
    {2, 45, 3.83426f, 1.17375f, 0.55769f, 0.65249f, 1.13463f},
    {6, 1, 0.16333f, 0.05000f, 0.00083f, 2.70000f, 0.04500f},
    {6, 2, 0.31033f, 0.09500f, 0.00242f, 2.43000f, 0.08550f},
    {6, 5, 0.66887f, 0.20476f, 0.01095f, 1.77147f, 0.18428f},
    {6, 20, 1.43476f, 0.43921f, 0.10078f, 0.36473f, 0.39529f},
    {6, 45, 1.61908f, 0.49564f, 0.30065f, 0.02618f, 0.44607f},
    // Damped by all it has in a tick, and no further
    {100, 1, 0.16333f, 0.05000f, 0.00083f, 0, 0},
    {100, 2, 0.16333f, 0.05000f, 0.00167f, 0, 0},
    {100, 45, 0.16333f, 0.05000f, 0.03750f, 0, 0},
};

enum { TICKS = 47 };

static const char *const ways[] = {"falls", "is pushed", "is kicked", "is kicked asleep", "has its speeds set", "is kicked at a place"};

static bool near(const float got, const float want, const char *where, const Damped *its, const int tick, const char *what)
{
    if (fabsf(got - want) < 0.0005f) return true;
    printf("    %s with a damping of %g, one that %s from tick %d, after %d: %s %g, and Godot's is %g\n", where, (double)its->damping, ways[its->way], its->at, tick,
           what, (double)got, (double)want);
    return false;
}

// A body beside Godot's of the same damping, in the 3D one's units
static bool as_godot(const char *where, const Damped *its, const int tick, const float speed, const float turned)
{
    bool right = true;
    const int since = tick - its->at + 1;
    for (size_t k = 0; k < sizeof godot / sizeof *godot; k++) {
        const bool falls = its->way == Way_Falls;
        if (godot[k].damping != its->damping || godot[k].tick != (falls ? tick : since)) continue;
        const bool forced = its->way == Way_Forced;
        right &= near(speed, falls ? godot[k].falls : forced ? godot[k].forced : godot[k].kicked, where, its, godot[k].tick, "its speed is");
        if (!falls) right &= near(turned, forced ? godot[k].forced_turn : godot[k].kicked_turn, where, its, godot[k].tick, "it turned by");
    }
    return right;
}

PURR_TEST(godot_damps_what_a_body_has_and_not_what_a_step_adds)
{
    static purr_world w;
    uint64_t hashes[2];
    for (int run = 0; run < 2; run++) {
        b3t_forget();
        b2t_forget();
        b3t_check(true, true);
        b2t_check(true, true);
        purr_world_init(&w, 1.0f / 60.0f);
        for (int tick = 1; tick <= TICKS; tick++) {
            if (run) b3t_forget(), b2t_forget();
            purr_world_tick(&w);
            int solid = 0, flat = 0;
            for (uint32_t i = 0; i < w.entities.next_unused; i++) {
                const purr_entity e = purr_entity_in_slot(&w.entities, i);
                if (!purr_has_Damped(&w, e)) continue;
                const Damped its = purr_get_Damped(&w, e);
                if (purr_has_Box3D_Body(&w, e)) {
                    solid++;
                    const Box3D_Body b = purr_get_Box3D_Body(&w, e);
                    const float speed = sqrtf(b.velocity.x * b.velocity.x + b.velocity.y * b.velocity.y + b.velocity.z * b.velocity.z);
                    PURR_CHECK(as_godot("3D,", &its, tick, speed, 2 * asinf(fabsf(b.rotation.value.y))));
                } else {
                    flat++;
                    const Box2D_Body b = purr_get_Box2D_Body(&w, e);
                    const float speed = sqrtf(b.velocity.x * b.velocity.x + b.velocity.y * b.velocity.y);
                    PURR_CHECK(as_godot("2D,", &its, tick, speed / 100, fabsf(b.angle) / 2.4f));
                }
            }
            PURR_REQUIRE(solid == 36 && flat == 36);
        }
        hashes[run] = purr_world_hash(&w);
        purr_world_free(&w);
    }
    PURR_CHECK(hashes[0] == hashes[1]);
}
