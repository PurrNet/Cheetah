// Values whose constructors are handed an object, in a game written in C# (compiler/csharp/tests/identity-made-from,
// whose lowered Purr this is): a Pose from a Transform, a Report from a Post that may be none, and a March whose base's
// constructor reads the Scout. `Take` makes one before it changes `taken` and one after, so the two differ by the 5 it
// adds each tick. The Post loses 1 a tick before the Scouts look (their file is after its own).

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The Scout that looks at the Post, and the one that looks at none
static bool find_scouts(Scout *looking, Scout *alone)
{
    int found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Scout(&world, e)) continue;
        const Scout scout = purr_get_Scout(&world, e);
        if (purr_entity_alive(&world.entities, scout.post)) *looking = scout;
        else *alone = scout;
        found++;
    }
    return found == 2;
}

static bool at(const purr_float3 v, const float x, const float y, const float z)
{
    return v.x == x && v.y == y && v.z == z;
}

PURR_TEST(identity_made_from_run_a_value_is_made_from_what_the_object_is_there)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Scout looking = {0}, alone = {0};
    for (int tick = 1; tick <= 5; tick++) {
        purr_world_tick(&world);
        PURR_REQUIRE(find_scouts(&looking, &alone));
        if (looking.hp != 7 - tick) printf("    at tick %d the Post was seen with %d, not %d\n", tick, looking.hp, 7 - tick);
        PURR_CHECK(looking.hp == 7 - tick && looking.twice == 2 * (7 - tick) && at(looking.place, 1, 2, 3));
        PURR_CHECK(alone.hp == -1 && alone.twice == 0 && at(alone.place, 0, 0, 0));
        PURR_CHECK(at(looking.mine, 10, 0, 0) && at(alone.mine, 20, 0, 0) && at(looking.up, 0, 1, 0));
        if (looking.before != 95 + 5 * tick || looking.after != 100 + 5 * tick)
            printf("    at tick %d the Marches cost %d and %d, not %d and %d\n", tick, looking.before, looking.after, 95 + 5 * tick, 100 + 5 * tick);
        PURR_CHECK(looking.before == 95 + 5 * tick && looking.after == 100 + 5 * tick && looking.total == 1 + 5 * tick);
    }
    purr_world_free(&world);
}
