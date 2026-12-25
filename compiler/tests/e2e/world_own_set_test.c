#include "game.h"
#include "purr_test.h"

// A system that changes its own Transform and other entities' through its World (world_own_set.purr): purrc read the
// row's copy of a `mut` component from lanes it never declared for one its World sets too, and the game's C didn't
// compile. Each row's own move and every push it was given are kept, tick by tick.

enum { PUSHERS = 250, TICKS = 12 };

PURR_TEST(world_own_set_keeps_the_rows_move_and_the_pushes)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    for (int t = 0; t < TICKS; t++) purr_world_tick(&w);
    int seen = 0;
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (!purr_has_Pusher(&w, e)) continue;
        seen++;
        const Pusher pusher = purr_get_Pusher(&w, e);
        const Transform transform = purr_get_Transform(&w, e);
        // The first of each 50 is named by the next 50 (49 for the last), those not a multiple of 3 pushing it
        int pushed_by = 0;
        if (pusher.id % 50 == 0) {
            for (int other = pusher.id + 1; other <= pusher.id + 50 && other < PUSHERS; other++) pushed_by += other % 3 != 0;
        }
        PURR_CHECK(pusher.kicks == pushed_by * TICKS);
        PURR_CHECK(transform.localPosition.x == (float)(pusher.id + pushed_by * TICKS));
        PURR_CHECK(transform.localPosition.y == (float)TICKS);
    }
    PURR_CHECK(seen == PUSHERS);
    purr_world_free(&w);
}
