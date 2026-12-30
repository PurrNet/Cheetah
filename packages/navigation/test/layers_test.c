#include <math.h>
#include <string.h>

#include "layers.h"
#include "purr_test.h"

// A region that's closed and opened (Navigation.SetLayers), where that's all of obstacle.purr a game has.

PURR_TEST(layers_set)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 0; t < 40; t++) purr_world_tick(&w);
    PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && fabsf(w.Log.length - 12) < 0.001f);
    w.Setup.bits = 0;
    float in_room = 0, aside = 0;
    for (int t = 0; t < 500 && !w.Log.done; t++) {
        purr_world_tick(&w);
        if (fabsf(w.Log.at.x) < 3.9f && fabsf(w.Log.at.z) < 2) in_room++;
        aside = fmaxf(aside, w.Log.at.z);
        if (t == 1) PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && fabsf(w.Log.length - 2 * hypotf(2, 4) - 8) < 0.001f);
    }
    PURR_CHECK(w.Log.done && in_room == 0 && aside > 3.6f);
    w.Setup.bits = 2;
    for (int t = 0; t < 2; t++) purr_world_tick(&w);
    PURR_CHECK(fabsf(w.Log.length - 12) < 0.001f);
    purr_world_free(&w);
}
