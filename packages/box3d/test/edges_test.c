#include <stdio.h>

#include "edges.h"
#include "purr_test.h"

// Box3D takes an edge between two triangles for an inner one by the points they share: a mesh whose triangles each have
// their own is cooked with one point a place, or a box slid over flat ground is thrown about by every edge it crosses.
PURR_TEST(box3d_nothing_catches_on_flat_ground)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    float kicked = 0;
    for (int i = 0; i < 120; i++) {
        purr_world_tick(&w);
        purr_local local = {0};
        purr_views views = {0};
        purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Told_local.rows == 16 && local.Told_local.apart == 0);
        if (i > 10 && local.Told_local.kicked > kicked) kicked = local.Told_local.kicked;
        purr_local_free(&local);
    }
    printf("  boxes slid over 3,200 flat triangles were kicked by %g at the most\n", kicked);
    PURR_CHECK(kicked < 0.05f);
    purr_world_free(&w);
}
