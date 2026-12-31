#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_sorted)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    for (int i = 0; i < 4; i++) {
        purr_event_log events = {0};
        purr_world_tick_events(&world, NULL, &events);
        purr_local_events(&local, &events);
        purr_event_log_free(&events);
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    }
    const Seen *const s = &world.Seen;
    PURR_CHECK(s->given == 1234);
    PURR_CHECK(s->count == 4321);
    PURR_CHECK(s->name == 4231);
    PURR_CHECK(s->tags == 1234);
    PURR_CHECK(s->near == 3241);
    PURR_CHECK(s->row == 4123);
    PURR_CHECK(s->before == 1234);
    PURR_CHECK(s->heard == 2134);
    PURR_CHECK(s->waited == 3214);
    const Mine *const m = &local.Mine;
    PURR_CHECK(m->drawn == 4231);
    PURR_CHECK(m->called == 4321);
    PURR_CHECK(m->theirs == 1234);
    PURR_CHECK(m->near == 2314);
    PURR_CHECK(m->heard == 4123);
    PURR_CHECK(m->stepped == 8457);
    purr_local_free(&local);
    purr_world_free(&world);
}
