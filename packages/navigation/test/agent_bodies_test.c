#include <math.h>

#include "agent_bodies.h"
#include "purr_test.h"

static purr_world w;

static Stood of(int lane)
{
    for (int i = 0; i < purr_list_count(w.Log.all); i++) {
        const Stood s = *(const Stood *)purr_list_at(w.Log.all, i, sizeof(Stood));
        if (s.n == lane) return s;
    }
    PURR_CHECK(!"no such lane");
    return (Stood){0};
}
static bool near(purr_float3 p, float x, float y, float z) { return fabsf(p.x - x) < 0.02f && fabsf(p.y - y) < 0.02f && fabsf(p.z - z) < 0.02f; }

PURR_TEST(agents_move_their_bodies)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    PURR_CHECK(purr_list_count(w.Log.all) == 4);
    PURR_CHECK(near(w.Log.deck, 60, 5, -3)); // ground on a body is where the body is, turned as it is
    w.Told.go = 1;
    for (int i = 0; i < 200; i++) purr_world_tick(&w);
    PURR_CHECK(near(of(0).at, -6, 1, 6)); // the static one's Transform, which is what an engine places its body by
    PURR_CHECK(near(of(1).at, -2, 1, 6) && near(of(1).body, -2, 1, 6));
    PURR_CHECK(near(of(2).body, 2, 1, 6));
    PURR_CHECK(w.Log.crate.z > 6.9f); // pushed ahead of it
    // The physics moves a dynamic one, and it's said that the agent can't
    PURR_CHECK(near(of(3).body, 6, 0.5f, 0) && !of(3).any && !of(3).placed && of(3).velocity.z == 0);
    // ...which it can once the body is kinematic: it goes where it was told
    w.Told.go = 2;
    for (int i = 0; i < 200; i++) purr_world_tick(&w);
    PURR_CHECK(near(of(3).body, 6, 1, 6) && near(of(3).at, 6, 1, 6));
}
