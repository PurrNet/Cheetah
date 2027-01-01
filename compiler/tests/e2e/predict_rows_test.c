#include "game.h"
#include "purr_test.h"

PURR_TEST(draw_pruned_rows)
{
    static purr_world before, after;
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    purr_world_init(&before, 1.0f / 60.0f);
    purr_world_copy(&after, &before);
    for (int i = 1; i <= 4; i++) {
        const purr_entity e = purr_entity_in_slot(&after.entities, i);
        Transform t = purr_get_Transform(&after, e);
        t.localPosition.x += i;
        purr_set_Transform(&after, e, t);
    }
    purr_local_correct(&local, &(purr_view_correction){.before = &before, .after = &after, .alpha = 1});
    for (int i = 1; i <= 4; i++) {
        // Pruning the first error moves the last into its row.
        purr_entity_snap(&after.entities, purr_entity_in_slot(&after.entities, i));
        local.Drawn.total = 0;
        purr_frame(&after, NULL, 1, NULL, NULL, 1, &local, &views);
        PURR_CHECK(local.Drawn.total == 6 + i * (i + 1) / 2);
    }
    purr_world_free(&after);
    purr_world_free(&before);
    purr_local_free(&local);
}
