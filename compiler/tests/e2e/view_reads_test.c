#include <math.h>

#include "game.h"
#include "purr_test.h"

static purr_world before;
static purr_world now;
static purr_local local;
static purr_views views;
static purr_devices devices;

static void frame(const purr_world *previous, const float alpha)
{
    purr_views_begin(&views, &devices);
    purr_frame(&now, previous, alpha, NULL, NULL, 1.0f, &local, &views);
}

// Each tick moves x by 4, y by 1, dir.z by 8 and pair.b by 2; on the second,
// `since` jumps to 50 alone and the Hops entity to x = 1000 whole.
PURR_TEST(view_reads_some_lanes_see_what_a_whole_read_sees)
{
    purr_local_init(&local);
    purr_world_init(&now, 1.0f / 20.0f);
    purr_world_tick(&now);

    purr_world_copy(&before, &now);
    purr_world_tick(&now);
    const uint64_t now_hash = purr_world_hash(&now);
    const uint64_t before_hash = purr_world_hash(&before);

    frame(&before, 0.25f);
    const Seen *s = &local.Seen;
    PURR_CHECK(s->x == 5.0f && s->wholeX == 5.0f);
    PURR_CHECK(s->dirZ == 10.0f && s->wholeDirZ == 10.0f);
    PURR_CHECK(s->pairB == 2.5f && s->wholePairB == 2.5f);
    PURR_CHECK(s->helperY == 2.5f && s->wholeY == 1.25f); // Through a helper handed it whole
    PURR_CHECK(s->since == 50.0f && s->wholeSince == 50.0f); // Jumped alone: as it is
    PURR_CHECK(s->radius == 3.0f); // [Snap]: as it is
    PURR_CHECK(s->queryRows == 1 && s->queryX == 5.0f && s->queryPairB == 2.5f);
    PURR_CHECK(s->hopX == 1000.0f); // Jumped whole: as it is
    PURR_CHECK(s->localX == 5.0f && s->marks == 1 && s->spotX == 0.5f);
    PURR_CHECK(local.Counts.kept == 7 && local.Counts.counted == 1); // The list as the call began, not with what it added
    PURR_CHECK(local.Tallies.apart == 2 && local.Tallies.held == 1); // Its one item, read before the call added one
    // Eight parameters: at (3, 4) then (4, 6) and (5, 8), a quarter of the way
    PURR_CHECK(local.Figured.shown == 1 && local.Figured.moving && local.Figured.atX == 4.25f && local.Figured.atY == 6.5f);
    PURR_CHECK(purr_list_count(local.Flat.corners) == 3 && purr_list_count(local.Flat.faces) == 3); // Its triangle, kept
    PURR_CHECK(fabsf(local.MaterialSeen.brightness - 0.45f) < 0.000001f && local.MaterialSeen.marks == 1);
    PURR_CHECK(purr_world_hash(&now) == now_hash && purr_world_hash(&before) == before_hash);

    frame(&before, 0.5f);
    PURR_CHECK(s->x == 6.0f && s->wholeX == 6.0f && s->queryX == 6.0f && s->localX == 6.0f);
    PURR_CHECK(fabsf(s->turnY - 0.36627f) < 0.0001f && s->turnY == s->wholeTurnY && s->turnY == s->rowTurnY); // sin 0.375: half way from a quarter to a half
    PURR_CHECK(s->marks == 2 && s->spotX == 1.0f); // The entity's local fields, kept from the frame before
    PURR_CHECK(local.Counts.kept == 7 && local.Counts.counted == 2);
    PURR_CHECK(local.Tallies.apart == 4 && local.Tallies.held == 2); // Each Into of the frame before added one
    PURR_CHECK(fabsf(local.MaterialSeen.brightness - 0.5f) < 0.000001f && local.MaterialSeen.marks == 2);
    PURR_CHECK(purr_world_hash(&now) == now_hash && purr_world_hash(&before) == before_hash);

    frame(NULL, 1.0f); // No tick before: the latest as it is
    PURR_CHECK(s->x == 8.0f && s->wholeX == 8.0f && s->queryX == 8.0f && s->pairB == 4.0f && s->helperY == 4.0f);
    PURR_CHECK(fabsf(local.MaterialSeen.brightness - 0.6f) < 0.000001f && local.MaterialSeen.marks == 3);
    PURR_CHECK(purr_world_hash(&now) == now_hash && purr_world_hash(&before) == before_hash);

    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&now);
}
