#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static bool at(const purr_float3 is, const float x, const float y, const float z)
{
    if (is.x != x || is.y != y || is.z != z) printf("  it's at %g %g %g, not %g %g %g\n", (double)is.x, (double)is.y, (double)is.z, (double)x, (double)y, (double)z);
    return is.x == x && is.y == y && is.z == z;
}

PURR_TEST(a_function_called_for_another_entity_knows_where_that_one_is)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4 && purr_get_Unit(&world, world.Said.last).marks == 0; i++) purr_world_tick(&world);
    const Unit top = purr_get_Unit(&world, world.Said.top), under = purr_get_Unit(&world, world.Said.under), last = purr_get_Unit(&world, world.Said.last);
    PURR_CHECK(at(top.own, 1, 2, 3) && top.rows == 1);
    PURR_CHECK(at(under.own, 21, 2, 3) && at(under.other, 1, 2, 3) && at(under.deeper, 2, 4, 6) && at(under.direct, 1, 2, 3));
    PURR_CHECK(at(last.own, 21, 12, 3) && at(last.other, 21, 2, 103) && at(last.deeper, 42, 4, 6) && at(last.direct, 21, 2, 3));
    PURR_CHECK(at(last.same, 63, 36, 9) && at(last.lifted, 21, 12, 3) && at(purr_get_Transform(&world, world.Said.last).localScale, 21, 12, 3) && last.marks == 1 && purr_entity_equal(last.whose, world.Said.last));
    const Eye eye = purr_get_Eye(&world, world.Said.eye);
    PURR_CHECK(at(eye.seen, 21, 12, 4) && at(eye.read, 21, 12, 3));
    purr_world_free(&world);
}
