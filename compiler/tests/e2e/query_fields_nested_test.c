#include "game.h"
#include "purr_test.h"

PURR_TEST(query_fields_held_by_the_loop_around)
{
    static purr_world w;
    static purr_local local;
    static purr_views views;
    purr_world_init(&w, 1.0f / 60);
    purr_local_init(&local);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Seen.wrong == 0);
    purr_local_free(&local);
    purr_world_free(&w);
}

PURR_TEST(query_fields_held_by_a_handlers_loop)
{
    static purr_world w;
    static purr_local local;
    static purr_views views;
    static purr_event_log events;
    purr_world_init(&w, 1.0f / 60);
    purr_local_init(&local);
    local.Seen.listens = true;
    w.Calls.now = true;
    purr_world_tick_events(&w, NULL, &events);
    purr_local_events(&local, &events);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Seen.heard == 40);
    PURR_CHECK(local.Seen.heardWrong == 0);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&w);
}
