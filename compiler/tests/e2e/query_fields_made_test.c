#include "game.h"
#include "purr_test.h"

PURR_TEST(query_fields_made_beside_the_views_own)
{
    static purr_world w;
    static purr_local local;
    static purr_views views;
    purr_world_init(&w, 1.0f / 60);
    purr_local_init(&local);
    for (int i = 0; i < 2; i++) purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Seen.views == 80);
    PURR_CHECK(local.Seen.wrong == 0);
    purr_local_free(&local);
    purr_world_free(&w);
}
