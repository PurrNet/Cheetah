#include "game.h"
#include "purr_test.h"

static purr_world before;
static purr_world now;
static purr_local local;
static purr_views views;
static purr_devices devices;

// A frame a quarter of the way from `before` to `now`, which is confirmed too.
static void frame(void)
{
    purr_views_begin(&views, &devices);
    purr_frame(&now, &before, 0.25f, &now, &before, 0.25f, &local, &views);
}

PURR_TEST(field_snap_draws_the_field_as_it_is_for_the_interval_it_jumped)
{
    purr_local_init(&local);
    purr_world_init(&now, 1.0f / 20.0f);
    purr_world_tick(&now); // Tick 0: everything moves on
    const Eight eight = purr_get_Eight(&now, *(const purr_entity *)purr_table_column(&now.arch1_Eight, &purr_columns_arch1_Eight, 0, 0));
    PURR_CHECK(eight.a == 1.0f && eight.b == 2.0f && eight.c == 2.0f && eight.h == 8.0f);
    purr_world_copy(&before, &now);
    purr_world_tick(&now); // Tick 1: the stance changes, the pose and the zoom jump

    frame();
    const Seen *seen = &local.Seen;
    PURR_CHECK(seen->stance == 1 && seen->since == 0.0f); // The new stance, its time from 0: never 0.75 to 0 backwards
    PURR_CHECK(seen->hand.x == 5.0f);                      // Its sibling blends: 4 then 8
    PURR_CHECK(seen->angle == 100.0f && seen->reach == 3.0f); // A struct field snaps all of it
    PURR_CHECK(seen->sway == 2.5f);                        // 2 then 4
    PURR_CHECK(seen->zoom == 50.0f && seen->drift == 1.25f); // A singleton's field: alone
    PURR_CHECK(seen->verifiedSince == 0.0f && seen->verifiedZoom == 50.0f); // Confirmed views the same
    PURR_CHECK(seen->rowSince == 0.0f);                    // A view's query rows the same
    PURR_CHECK(now.Lens.purr_snaps_zoom == 1 && before.Lens.purr_snaps_zoom == 0);
    PURR_CHECK(seen->heat == 40.0f && seen->at.x == 100.0f); // A struct of another kind: none of the last one's 2 and 4
    PURR_CHECK(seen->wholeHeat == 40.0f && seen->verifiedHeat == 40.0f && seen->rowHeat == 40.0f);
    PURR_CHECK(seen->thinkerSway == 2.5f);                 // What holds it blends
    PURR_CHECK(seen->headHeat == 11.0f);                   // Of the same kind: 1 then 41

    purr_world_copy(&before, &now);
    purr_world_tick(&now); // Tick 2: an ordinary one, which blends again
    frame();
    PURR_CHECK(seen->since == 0.0625f); // 0 then 0.25
    PURR_CHECK(seen->hand.x == 9.0f);
    PURR_CHECK(seen->angle == 102.5f && seen->reach == 3.0f);
    PURR_CHECK(seen->zoom == 50.25f && seen->drift == 2.25f);
    PURR_CHECK(seen->verifiedSince == 0.0625f && seen->rowSince == 0.0625f);
    PURR_CHECK(seen->heat == 40.25f && seen->at.x == 101.0f && seen->rowHeat == 40.25f && seen->verifiedHeat == 40.25f);

    // The count is the match's own: in its snapshots and its hash
    purr_world_copy(&before, &now);
    PURR_CHECK(before.Lens.purr_snaps_zoom == 1 && purr_world_hash(&before) == purr_world_hash(&now));
    before.Lens.purr_snaps_zoom = 2;
    PURR_CHECK(purr_world_hash(&before) != purr_world_hash(&now));

    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&now);
}
