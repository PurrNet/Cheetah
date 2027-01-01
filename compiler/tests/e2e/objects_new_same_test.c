#include "game.h"
#include "purr_test.h"

PURR_TEST(a_new_object_is_no_other)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&w);
        PURR_CHECK(w.Bag.seen == 2 + 16);
    }
    purr_world_free(&w);
}
