// An object put in place of a variable's element had a count as if something held it there, and was never let go of: a match
// that did it each tick had more of them each tick (objects_put.purr)

#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_put_in_a_variables_list_go)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    for (int t = 1; t <= 8; t++) {
        purr_world_tick(&w);
        for (uint32_t i = 0; i < w.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (!purr_has_Hold(&w, e)) continue;
            PURR_CHECK(purr_get_Hold(&w, e).sum == t * (4 + 4 + 4 + 1 + 5 + 4 + 5));
        }
        // Each of the ten has the first of its variable's, and the two it has in its list
        for (size_t i = 0; i < sizeof w.purr_stores / sizeof w.purr_stores[0]; i++) PURR_CHECK(w.purr_stores[i].live_count == 30u);
    }
    purr_world_free(&w);
}
