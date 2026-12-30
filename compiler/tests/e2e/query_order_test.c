#include "game.h"
#include "purr_test.h"

// A view loads only what of its query's rows its code reads, and follows the query into the functions it's handed to
// (query_row_reads). One that has the components in another order reads each one's own fields all the same.

static purr_world world;
static purr_local local;
static purr_views views;

PURR_TEST(query_order_reads_each_components_own_fields)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.sum == 1040);
    purr_local_free(&local);
    purr_world_free(&world);
}
