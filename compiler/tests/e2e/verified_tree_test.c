#include "game.h"
#include "purr_test.h"

static purr_world p, q;
static purr_local local;
static purr_views views;

PURR_TEST(verified_tree_is_read_whole)
{
    purr_local_init(&local);
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_tick(&q);
    purr_world_copy(&p, &q);
    purr_world_tick(&p);
    purr_world_tick(&p);
    purr_frame(&p, NULL, 1, &q, NULL, 1, &local, &views);
    PURR_CHECK(local.Drawn.predicted == 3 + 12 + 100);
    PURR_CHECK(local.Drawn.confirmed == 1 + 10 + 100);
    purr_local_free(&local);
    purr_world_free(&p);
    purr_world_free(&q);
}
