// IK set in a tick by simulated C# (compiler/csharp/tests/identity-purr-animator-ik, whose lowered Purr this is), on a
// humanoid turned a quarter about y and twice the size (identity_purr_animator_ik.purr): Unity's goals are the
// world's, and the bones GetBoneTransform reads in the world reach them in the same tick.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static bool near3(purr_float3 v, float x, float y, float z)
{
    return fabsf(v.x - x) <= 1e-4f && fabsf(v.y - y) <= 1e-4f && fabsf(v.z - z) <= 1e-4f;
}

PURR_TEST(identity_purr_animator_ik_reaches_goals_in_the_world)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    const Seen s = w.Seen;
    // A humanoid's foot by its AvatarIKGoal, and a hand by its bone's path
    PURR_CHECK(near3(s.foot, 3.6f, 0.6f, 1.2f));
    PURR_CHECK(near3(s.hand, 3.6f, 3.0f, 2.0f));
    // The right hand turned to the world's own rotation, whatever the object's turn
    const purr_float4 q = s.turned.value;
    PURR_CHECK(fabsf(q.x) <= 1e-4f && fabsf(q.y) <= 1e-4f && fabsf(q.z) <= 1e-4f && fabsf(fabsf(q.w) - 1) <= 1e-4f);
    purr_world_free(&w);
}

// Reach, ordered after Count, is still before the animator's step: the foot's weight it gives from the second tick is
// solved in that tick's step, so the foot leaves the first tick off its goal and the second on it
PURR_TEST(identity_purr_animator_ik_an_ordered_goal_is_in_its_ticks_step)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    const purr_float3 first = w.Seen.foot;
    purr_world_tick(&w);
    const purr_float3 second = w.Seen.foot;
    if (near3(first, 3.6f, 0.6f, 1.2f) || !near3(second, 3.6f, 0.6f, 1.2f))
        printf("    the foot leaves tick 1 at (%g, %g, %g) and tick 2 at (%g, %g, %g), not off and on its goal\n",
            first.x, first.y, first.z, second.x, second.y, second.z);
    PURR_CHECK(!near3(first, 3.6f, 0.6f, 1.2f));
    PURR_CHECK(near3(second, 3.6f, 0.6f, 1.2f));
    purr_world_free(&w);
}
