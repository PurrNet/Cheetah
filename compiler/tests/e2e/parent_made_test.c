// An object put under one the same code has just spawned: compiler/tests/e2e/parent_made.purr

#include "game.h"
#include "purr_test.h"

PURR_TEST(parent_just_spawned_is_read_and_changed_through_parent)
{
    static purr_world w;
    purr_world_init(&w, 0.05f);
    purr_world_tick(&w);
    PURR_CHECK(w.Seen.step == 1 && w.Seen.same == 1 && w.Seen.direct == 42);
    PURR_CHECK(w.Seen.has == 1 && w.Seen.through == 42);
    PURR_CHECK(w.Seen.called == 50);
    purr_world_tick(&w);
    PURR_CHECK(w.Seen.next == 50);
    purr_world_free(&w);
}
