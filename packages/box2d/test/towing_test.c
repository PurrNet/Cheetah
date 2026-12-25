#include <math.h>
#include <stdio.h>
#include "towing.h"
#include "purr_test.h"

void b2t_forget(void);

static purr_entity at(purr_list list, int index)
{
    return *(const purr_entity *)purr_list_at(list, index, sizeof(purr_entity));
}
static void tick(purr_world *w, int count) { for (int i = 0; i < count; i++) purr_world_tick(w); }

// Unity AddForce gives each tractor one tick's impulse before Box2D steps. Compare the load still
// visible to BreakJoints at the end of one and four substeps, without requiring a missed break.
PURR_TEST(box2d_rope_reaction_after_towing)
{
    for (int steps = 1; steps <= 4; steps *= 4) {
        static purr_world w;
        b2t_forget();
        purr_world_init(&w, 0.02f);
        w.Tow.setup = true;
        w.Box2D_Physics.substeps = steps;
        tick(&w, 2);
        PURR_REQUIRE(purr_map_count(w.Box2D_Physics.joints) == 2);
        float peak = 0;
        int broken = 0;
        for (int frame = 0; frame < 30; frame++) {
            for (int i = 1; i <= 2; i++) {
                const purr_entity tractor = at(w.Tow.bodies, i);
                Box2D_Body body = purr_get_Box2D_Body(&w, tractor);
                body.impulse.x = 160.0f * 0.02f;
                purr_set_Box2D_Body(&w, tractor, body);
            }
            purr_world_tick(&w);
            broken = 0;
            for (int i = 0; i < 2; i++) {
                const Box2D_Joint rope = purr_get_Box2D_Joint(&w, at(w.Tow.joints, i));
                const float load = sqrtf(rope.force.x * rope.force.x + rope.force.y * rope.force.y);
                PURR_CHECK(isfinite(load));
                if (load > peak) peak = load;
                if (!rope.enabled) broken++;
            }
        }
        const float x = purr_get_Box2D_Body(&w, at(w.Tow.bodies, 0)).position.x;
        printf("  towing with substeps=%d: rover x %.5f, peak reported %.5f N, %d ropes broke\n", steps, (double)x, (double)peak, broken);
        PURR_CHECK(x > -7.0f);
        PURR_CHECK((peak > 30) == (broken > 0));
        if (steps == 1) PURR_CHECK(broken == 2);
        purr_world_free(&w);
    }
}
