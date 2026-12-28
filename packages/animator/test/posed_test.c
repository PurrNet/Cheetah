#include <math.h>
#include <stdio.h>

#include "posed.h"
#include "purr/pack.h"
#include "purr_test.h"

// Entities on bones (posed.purr): a tick that reads where one is, or where what's under it is, reads the pose the
// animator played that tick, as the package's own functions give it.

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static bool same(const char *what, const int tick, const purr_float3 v, const purr_float3 wanted)
{
    if (fabsf(v.x - wanted.x) < 1e-4f && fabsf(v.y - wanted.y) < 1e-4f && fabsf(v.z - wanted.z) < 1e-4f) return true;
    printf("    tick %d: %s (%g %g %g), wanted (%g %g %g)\n", tick, what, (double)v.x, (double)v.y, (double)v.z,
           (double)wanted.x, (double)wanted.y, (double)wanted.z);
    return false;
}

PURR_TEST(entities_on_bones_are_where_this_ticks_pose_has_them)
{
    static purr_world w;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 16.0f);
    int moved = 0;
    purr_float3 last = {0};
    for (int tick = 0; tick < 24; tick++) {
        purr_world_tick(&w);
        const Boxer b = purr_get_Boxer(&w, w.Seen.fighter);
        PURR_CHECK(same("the hand", tick, b.hand, b.wantedHand));
        PURR_CHECK(same("the finger", tick, b.fingerAt, b.wantedFinger));
        PURR_CHECK(same("the muzzle", tick, b.muzzleAt, b.wantedMuzzle));
        // Given at tick 4, by a tick method after the one that reads: there from the next
        if (tick > 4) PURR_CHECK(same("the sword", tick, b.swordAt, b.wantedSword));
        else PURR_CHECK(same("the sword before", tick, b.swordAt, (purr_float3){13, 0, 0}));
        if (tick > 4) PURR_CHECK(same("the bone taken off", tick, b.looseAt, (purr_float3){10, 7, 0}));
        if (tick && (fabsf(b.hand.x - last.x) > 1e-4f || fabsf(b.hand.y - last.y) > 1e-4f || fabsf(b.hand.z - last.z) > 1e-4f)) moved++;
        last = b.hand;
    }
    PURR_CHECK(moved > 12); // (else the last tick's pose would pass for this one's)
    purr_world_free(&w);
}
