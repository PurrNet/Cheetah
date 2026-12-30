#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool is(const purr_rect r, const float x, const float y, const float width, const float height)
{
    return r.x == x && r.y == y && r.width == width && r.height == height;
}

PURR_TEST(written_values_say_their_types)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Written.sum == 10);
    PURR_CHECK(world.Written.mean == 1.75f);
    PURR_CHECK(world.Written.nested == 22);
    PURR_CHECK(world.Written.picked == 27);
    PURR_CHECK(world.Written.mapped == 32);
    PURR_CHECK(world.Written.counted == 32);
    PURR_CHECK(world.Written.kinds == 2);
    const purr_str first = purr_text_read(&world.heap, world.Written.first);
    PURR_CHECK(first.bytes == 5 && memcmp(first.ptr, "north", 5) == 0);
    PURR_CHECK(is(world.Written.corner, 3, 4, 30, 40));
    PURR_CHECK(is(world.Written.both, 3, 4, 5, 6));
    PURR_CHECK(is(world.Written.side, 1, 2, 3, 4));
    PURR_CHECK(world.Written.places == 21223); // Each asked once, in turn: (1, 2) and (2, 3)
    purr_world_free(&world);
}
