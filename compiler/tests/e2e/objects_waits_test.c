#include "game.h"
#include "purr_test.h"

static uint32_t live(const purr_world *w)
{
    uint32_t n = 0;
    for (size_t i = 0; i < sizeof w->purr_stores / sizeof w->purr_stores[0]; i++) n += w->purr_stores[i].live_count;
    return n;
}

// A task holds the objects its code can still name, and lets go of the others as it waits, as C#'s does
PURR_TEST(a_waiting_task_keeps_only_what_it_can_name)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 30; i++) purr_world_tick(&w);
    const State *const s = &w.State;
    PURR_CHECK(s->block == 11);
    PURR_CHECK(s->loop == 20);
    PURR_CHECK(s->each == 61);
    PURR_CHECK(s->maybe == 40);
    PURR_CHECK(s->called == 50);
    PURR_CHECK(s->given == 60);
    PURR_CHECK(s->back == 61);
    PURR_CHECK(s->kept > 71);
    PURR_CHECK(s->arm == 80);
    PURR_CHECK(s->fails == 201);
    PURR_CHECK(live(&w) == 7); // Three items with a list each, and the list two places have
    purr_world_free(&w);
}
