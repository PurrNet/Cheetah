#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_interpolate)
{
    static purr_world world, before;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    purr_world_init(&before, 1.0f);
    purr_local_init(&local);
    purr_world_tick(&world);
    purr_world_tick(&world);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 0.01f, &local, &views);
    int jumps = 0, was_kind = local.Seen.kind;
    for (int i = 0; i < 9; i++) {
        purr_world_copy(&before, &world);
        purr_world_tick(&world);
        const float was = 3.0f + (float)i;
        purr_frame(&world, &before, 1.0f, NULL, NULL, 0.01f, &local, &views); // The tick's end: what the object is
        const int kind = local.Seen.kind;
        const bool jumped = kind != was_kind;
        PURR_CHECK(local.Seen.arm == was + 1.0f && local.Seen.same == was + 1.0f && kind < 100);
        for (int k = 0; k < 4; k++) {
            const float t = (float)k * 0.25f;
            purr_frame(&world, &before, t, NULL, NULL, 0.01f, &local, &views);
            const float shown = jumped ? was + 1.0f : was + t * t;
            PURR_CHECK(local.Seen.arm == shown && local.Seen.same == shown);
            PURR_CHECK(local.Seen.kind == (jumped ? kind : kind + 100));
            PURR_CHECK(local.Seen.listed == was + 1.0f);
        }
        jumps += jumped;
        was_kind = kind;
    }
    PURR_CHECK(jumps == 2);
    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&world);
}
