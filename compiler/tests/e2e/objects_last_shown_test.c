#include "game.h"
#include "purr_test.h"

static purr_world w;
static purr_local local;
static purr_views views;

static void frame(void) { purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views); }

PURR_TEST(hidden_tells_what_was_shown)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_world_tick(&w);
    frame();
    const Seen *const seen = &local.Seen;
    PURR_CHECK(seen->shown == 100 && seen->times == 0);

    w.Ask.kill = 2; // Nothing has its bag any more
    purr_world_tick(&w);
    frame();
    PURR_CHECK(seen->times == 1 && seen->id == 2 && seen->coins == 20 && seen->letters == 5 && seen->heat == 2);

    w.Ask.kill = 1; // ...and others get its place before the next frame
    purr_world_tick(&w);
    for (int i = 0; i < 3; i++) {
        w.Ask.make = 7 + i;
        purr_world_tick(&w);
    }
    frame();
    PURR_CHECK(seen->times == 2 && seen->id == 1 && seen->coins == 10 && seen->letters == 5 && seen->heat == 1);
    PURR_CHECK(seen->shown == 100 + 3 * 990);

    w.Ask.change = 3; // One that changed before it went
    purr_world_tick(&w);
    w.Ask.kill = 3;
    purr_world_tick(&w);
    frame();
    PURR_CHECK(seen->times == 3 && seen->id == 3 && seen->coins == 30 && seen->letters == 5 && seen->heat == 3);

    w.Ask.change = 4; // ...and where a frame showed it changed
    purr_world_tick(&w);
    frame();
    w.Ask.change = 0;
    w.Ask.kill = 4;
    purr_world_tick(&w);
    frame();
    PURR_CHECK(seen->times == 4 && seen->id == 4 && seen->coins == 1040 && seen->letters == 7 && seen->heat == 1004);
    purr_local_free(&local);
    purr_world_free(&w);
}
