// Casts past one-way platforms (one_way_casts.purr): with QueryFilter.oneWay a shape or a ray goes through a platform
// from where it lets bodies through, and through one it starts in, and meets it from where it's solid; without it, it
// meets the platform from anywhere, as it always has.

#include <stdbool.h>
#include <stdio.h>

#include "oneway_casts.h"
#include "purr/math.h"
#include "purr_test.h"

static purr_world w;

static bool near(const float x, const float y)
{
    return purr_abs_f(x - y) < 0.01f;
}

PURR_TEST(box2d_casts_pass_one_way_platforms)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    const Answers a = w.Answers;
    printf("    up %g, down %g, side %g, inside %g, asked %g, turned onto %g, turned past %g, all %d, ray %g\n", (double)a.up,
           (double)a.down, (double)a.side, (double)a.inside, (double)a.asked, (double)a.turnedOnto, (double)a.turnedPast, a.all,
           (double)a.ray);
    PURR_CHECK(a.up == 1.0f);
    PURR_CHECK(near(a.down, (6.0f - 3.75f) / 5.0f));
    PURR_CHECK(a.side == 1.0f);
    PURR_CHECK(near(a.inside, (3.0f - 0.5f) / 5.0f));
    PURR_CHECK(near(a.asked, (2.25f - 1.0f) / 5.0f));
    PURR_CHECK(near(a.turnedOnto, (19.25f - 17.0f) / 6.0f));
    PURR_CHECK(a.turnedPast == 1.0f);
    PURR_CHECK(a.all == 0);
    PURR_CHECK(a.ray == 1.0f);
    purr_world_free(&w);
}
