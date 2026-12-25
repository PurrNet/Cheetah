#include <string.h>

#include "game.h"
#include "purr_test.h"

// The Main scene is slot 0; its Setup spawns these in order.
static purr_entity SMALL;
static purr_entity WIDE;

static bool is(const purr_str s, const char *expected)
{
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

// A snapshot kept beside the world, as a client keeps one: each tick writes its
// rows apart, so only the lanes a system writes are begun and put back.
PURR_TEST(wide_lanes_written_apart_beside_a_snapshot)
{
    purr_world world = {0}, kept = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    SMALL = purr_entity_in_slot(&world.entities, 1);
    WIDE = purr_entity_in_slot(&world.entities, 2);
    for (int tick = 1; tick <= 6; tick++) {
        purr_world_free(&kept);
        purr_world_copy(&kept, &world);
        purr_world_tick(&world);
    }
    PURR_REQUIRE(purr_has_Small(&world, SMALL) && purr_has_Wide(&world, WIDE));
    const Small s = purr_get_Small(&world, SMALL);
    // The second element's field: on a mask that took it for the first's, it was lost
    PURR_CHECK(s.pair.at[1].b == 18 && s.pair.at[0].b == 0 && s.touched == 6);
    const Wide w = purr_get_Wide(&world, WIDE);
    PURR_CHECK(w.steps == 6 && w.x == 3.0f && w.speed == 0.5f && w.spare.at[40] == 7.0f && w.spare.at[0] == 0.0f);
    PURR_CHECK(is(purr_text_read(&world.heap, w.name), "even"));
    // The snapshot is as the world was a tick before
    const Wide before = purr_get_Wide(&kept, WIDE);
    PURR_CHECK(before.steps == 5 && before.x == 2.5f && before.spare.at[40] == 7.0f);
    purr_world_free(&kept);
    purr_world_free(&world);
}
