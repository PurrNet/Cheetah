// What is under an entity as it's destroyed by DestroyAlone<T>: compiler/tests/e2e/destroy_alone.purr.

#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static bool alive(const purr_world *w, const purr_entity e)
{
    return purr_entity_alive(&w->entities, e);
}

static bool under(const purr_world *w, const int which, const purr_entity parent)
{
    return purr_entity_equal(w->Yard.under.at[which], parent);
}

PURR_TEST(a_destroy_lets_go_of_who_is_there_as_it_is_done)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    const Yard y = w.Yard;
    PURR_CHECK(under(&w, 0, y.cart) && under(&w, 2, y.cart) && under(&w, 4, y.cart) && under(&w, 3, y.rider));
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(!alive(&w, y.cart) && !alive(&w, y.wheel));
    PURR_CHECK(alive(&w, y.rider) && under(&w, 0, (purr_entity){0}));
    PURR_CHECK(alive(&w, y.late) && under(&w, 1, (purr_entity){0}));
    PURR_CHECK(alive(&w, y.leaver) && under(&w, 2, y.other));
    PURR_CHECK(alive(&w, y.bag) && under(&w, 3, y.rider));
    // Each where it was
    PURR_CHECK(purr_get_Transform(&w, y.rider).localPosition.x == 11.0f);
    PURR_CHECK(purr_get_Transform(&w, y.late).localPosition.x == 12.0f);
    PURR_CHECK(purr_get_Transform(&w, y.leaver).localPosition.x == -37.0f); // 13, on what stands at 50
    // Another component's, a sparse one, through an Entity<Cart>
    PURR_CHECK(!alive(&w, y.second) && !alive(&w, y.plain));
    PURR_CHECK(alive(&w, y.ticketed) && under(&w, 5, (purr_entity){0}));
    purr_world_free(&w);
}
