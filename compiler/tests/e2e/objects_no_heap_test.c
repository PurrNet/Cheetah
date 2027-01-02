#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_no_heap)
{
    static purr_world w;
    static purr_local local, again;
    static purr_views views;
    purr_local_init(&local);
    purr_world_init(&w, 1.0f);
    for (int t = 1; t <= 6; t++) {
        purr_event_log events = {0};
        purr_world_tick_events(&w, NULL, &events);
        purr_local_events(&local, &events);
        purr_event_log_free(&events);
        purr_frame(&w, NULL, 1, &w, NULL, 1, &local, &views);
        const int first = 7 + 100 * ((t > 5 ? 5 : t) - 1); // What the first one has, which a row and this machine keep
        PURR_CHECK(local.Log.seen == 7 * t);
        PURR_CHECK(local.Log.rows == first + (t > 1 ? 14 : 0) + (t > 2 ? 21 : 0));
        PURR_CHECK(local.Log.now == first);
        purr_local_lent(&local, &w, &w); // As a new build comes in, around these
        const uint32_t size = purr_local_pack(&local, NULL, 0);
        uint8_t *bytes = malloc(size);
        PURR_REQUIRE(bytes);
        PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
        PURR_REQUIRE(purr_local_unpack(&again, bytes, size));
        free(bytes);
        purr_local_free(&local);
        local = again;
        memset(&again, 0, sizeof again);
        purr_local_lent(&local, &w, &w);
    }
    purr_local_free(&local);
    purr_world_free(&w);
}
