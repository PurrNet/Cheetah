// Where the bodies of a scene code spawns are (scenes.purr): in the tick that spawns it, from its root wherever code has
// that by then, and as the step first has them

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "purr_test.h"
#include "scenes.h"

static purr_world w;

static bool is_at(const char *what, const purr_float3 at, const float x, const float y, const float z)
{
    if (fabsf(at.x - x) < 0.001f && fabsf(at.y - y) < 0.001f && fabsf(at.z - z) < 0.001f) return true;
    printf("    %s is at %.3f %.3f %.3f, not %.3f %.3f %.3f\n", what, (double)at.x, (double)at.y, (double)at.z, (double)x, (double)y, (double)z);
    return false;
}

static bool is_at_2d(const char *what, const purr_float2 at, const float x, const float y)
{
    return is_at(what, (purr_float3){at.x, at.y, 0}, x, y, 0);
}

PURR_TEST(godot_scenes_bodies_are_where_the_root_is)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    const Seen *const s = &w.Seen;
    PURR_CHECK(is_at("the turret", s->turret, 10, 2, 0));
    PURR_CHECK(is_at("the light under it", s->light, 13, 2, 0));
    PURR_CHECK(is_at("the plate that goes with it", s->plate, 10, 2, -1));
    PURR_CHECK(is_at("the turret, the tank moved on", s->moved, 20, 2, 0));
    PURR_CHECK(is_at("the turret, moved itself and then with the tank", s->aimed, 20, 5, 1));
    PURR_CHECK(is_at("the flag on the tank", s->flag, 20, 9, 1));
    PURR_CHECK(is_at("a tank put under a node", s->pushed, 105, 0, 0));
    PURR_CHECK(is_at("the turret of that one", s->pushedTurret, 105, 2, 0));
    PURR_CHECK(is_at("the camp's turret", s->campTurret, 0, 0, 46));
    const purr_entity turret = purr_get_Unit(&w, s->camp).turret;
    PURR_CHECK(is_at("the weight of that, from it", purr_get_Lopsided(&w, turret).center, 1, 0, 0));
    PURR_CHECK(is_at("the turret of a camp under a node", s->underTurret, 110, 0, -4));
    PURR_CHECK(is_at_2d("the flat turret", s->flatTurret, 0, 10));
    PURR_CHECK(is_at_2d("the light under it", s->flatLight, 0, 11));

    // Under one twice as large at (0, 0, 200): (10, 0, 0) of it is (20, 0, 200), and the scene's (4, 0, 0) is 8 from there
    PURR_CHECK(is_at("a turret twice as far", s->wideTurret, 28, 0, 200));
    PURR_CHECK(is_at("the sail on a mast twice as far", s->wideSail, 20, 2, 212));
    PURR_CHECK(is_at("the light that far too", s->wideLight, 20, 2, 200));
    PURR_CHECK(is_at("that turret, its root moved on", s->wideMoved, 48, 0, 200));
    PURR_CHECK(is_at("the turret of a root three times as large", s->largeTurret, 12, 30, 0));
    PURR_CHECK(is_at("the turret of a tank put under the larger one", s->pushedWideTurret, 0, 4, 210));
    PURR_CHECK(is_at("the flag on that tank", s->pushedWideFlag, 0, 18, 210));
    PURR_CHECK(is_at_2d("a turret mirrored", s->flippedTurret, 42, 1));
    PURR_CHECK(is_at_2d("the light under it", s->flippedLight, 42 - cosf(0.5f), 1 + sinf(0.5f)));
    PURR_CHECK(fabsf(s->flippedAngle - (3.1415927f - 0.5f)) < 0.001f);

    purr_world_tick(&w); // ...and after it
    PURR_CHECK(is_at("a turret twice as far", s->wideAfter, 48, 0, 200));
    PURR_CHECK(is_at("the sail on a mast twice as far", s->wideSailAfter, 40, 2, 212));
    PURR_CHECK(is_at("the anchor of a rope twice as long", s->anchor, 8, 0, -12));
    PURR_CHECK(is_at("the turret of a root three times as large", s->largeAfter, 12, 30, 0));
    PURR_CHECK(is_at("the turret of a tank put under the larger one", s->pushedWideAfter, 0, 4, 210));
    PURR_CHECK(is_at_2d("a turret mirrored", s->flippedAfter, 42, 1));
    PURR_CHECK(is_at("the turret", s->turretAfter, 20, 5, 1));
    PURR_CHECK(is_at("the light under it", s->lightAfter, 23, 5, 1));
    PURR_CHECK(is_at("the plate that goes with it", s->plateAfter, 20, 5, 0));
    PURR_CHECK(is_at("the camp's turret", s->campAfter, 0, 0, 46));
    PURR_CHECK(is_at("the turret of a camp under a node", s->underAfter, 110, 0, -4));
    PURR_CHECK(is_at("the sail on the mast of that one", s->sailAfter, 116, 1, 0));
    PURR_CHECK(is_at("the sail of one whose turret is gone", s->lonelyAfter, 106, 1, 0));
    PURR_CHECK(is_at_2d("the flat turret", s->flatAfter, 0, 10));
    PURR_CHECK(is_at("the turret's last step", s->stepAt, 20, 5, 1));
    PURR_CHECK(s->apart);
    PURR_CHECK(s->besides);
    PURR_CHECK(s->foldedOff);
    PURR_CHECK(s->owners == 2); // The tank and its light: a body that is only a body takes none
    purr_world_free(&w);
}
