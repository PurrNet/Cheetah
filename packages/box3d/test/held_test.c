// Where a kinematic body's weight is. As Unity 6000.0.85f2 and 6000.3.29f1 have it: on where the body is where it never was
// dynamic, and where it was as it stopped being that, until it's dynamic again. And as Unreal has it, which asks for its
// shapes' (LocalCenterOf's and MassOf's `kinematic`): the same as if it were dynamic.

#include <math.h>
#include <stdio.h>

#include "held.h"
#include "purr_test.h"

enum { TICKS = 12 };

void b3t_keep(bool on); // Whether the bridge keeps its simulation from tick to tick
void b3t_forget(void);

static purr_world w;

static bool reads(const int which, const int tick, const float center, const float shapes, const float mass, const float shapes_mass)
{
    const purr_entity e = *(const purr_entity *)purr_list_at(w.Weights.bodies, which, sizeof(purr_entity));
    const Reads r = purr_get_Reads(&w, e);
    const bool right = fabsf(r.center.x - center) < 1e-5f && r.center.y == 0 && r.center.z == 0 && fabsf(r.world.x - center) < 1e-5f && fabsf(r.world.z - 10.0f * (float)which) < 1e-4f
                       && fabsf(r.shapes.x - shapes) < 1e-5f && fabsf(r.mass - mass) < 1e-3f && fabsf(r.shapesMass - shapes_mass) < 1e-3f;
    if (!right)
        printf("    body %d at tick %d: %g (%g by its shapes), %g kg (%g by its shapes)\n", which, tick, (double)r.center.x, (double)r.shapes.x, (double)r.mass, (double)r.shapesMass);
    return right;
}

PURR_TEST(box3d_where_a_kinematic_bodys_weight_is)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w); // No body has stepped before the first
    for (int tick = 2; tick <= TICKS; tick++) {
        purr_world_tick(&w);
        const bool held = tick >= 3 && tick < 8;
        PURR_CHECK(reads(0, tick, 0, 1, 0, 20));
        PURR_CHECK(reads(1, tick, 1, 1, held ? 0 : 20, 20));
        PURR_CHECK(reads(2, tick, 0.25f, 0.25f, held ? 0 : 20, 20));
        PURR_CHECK(reads(3, tick, 0, 1, 0, 5));
    }
    purr_world_free(&w);
}

// Set back to any of its ticks it goes on the same, with the C state it had, with another's and with none
PURR_TEST(box3d_a_held_bodys_weight_replays)
{
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        purr_world_copy(&saved[i], &w);
    }
    for (int way = 0; way < 3; way++) {
        b3t_keep(way != 1);
        for (int from = 0; from < TICKS - 1; from++) {
            purr_world_copy(&w, &saved[from]);
            for (int i = from + 1; i < TICKS; i++) {
                if (way == 2) b3t_forget();
                purr_world_tick(&w);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    b3t_keep(true);
    for (int i = 0; i < TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}
