// A character with no CollisionFilter (characters.purr), as the web's are: off, or letting bodies through, a box dropped
// on it falls through it to the floor, as one does through a character that has a filter (mover_test.c); on again, the
// next one lands on its head, as it's on every layer again. One that was never off is given no filter.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "characters.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Characters.tick < tick) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static float height(purr_world *w, purr_list of, const int i)
{
    return purr_get_Box3D_Body(w, *(const purr_entity *)purr_list_at(of, i, sizeof(purr_entity))).position.y;
}

PURR_TEST(box3d_a_character_thats_off_or_lets_bodies_through_stops_none)
{
    static purr_world w;
    start(&w);
    tick_to(&w, 85);
    const float off = height(&w, w.Characters.first, 0), through = height(&w, w.Characters.first, 1),
                stands = height(&w, w.Characters.first, 2);
    printf("    tick 85, the box dropped on the one that's off is at %.3f, on the one that lets bodies through at %.3f, on the one that "
           "stands at %.3f\n", (double)off, (double)through, (double)stands);
    PURR_CHECK(off > 0.45f && off < 0.55f);
    PURR_CHECK(through > 0.45f && through < 0.55f);
    PURR_CHECK(stands > 1.5f);
    purr_world_free(&w);
}

PURR_TEST(box3d_on_again_it_stops_them)
{
    static purr_world w;
    start(&w);
    tick_to(&w, 140);
    const float off = height(&w, w.Characters.second, 0), through = height(&w, w.Characters.second, 1);
    printf("    tick 140, the box dropped on the one that was off is at %.3f, on the one that let bodies through at %.3f\n", (double)off,
           (double)through);
    PURR_CHECK(off > 1.5f);
    PURR_CHECK(through > 1.5f);
    purr_world_free(&w);
}

PURR_TEST(box3d_one_thats_never_off_is_given_no_filter)
{
    static purr_world w;
    start(&w);
    tick_to(&w, 30);
    const purr_entity *stand = (const purr_entity *)purr_list_at(w.Characters.stand, 0, sizeof(purr_entity));
    PURR_CHECK(purr_has_Box3D_CollisionFilter(&w, stand[0]));
    PURR_CHECK(purr_has_Box3D_CollisionFilter(&w, stand[1]));
    PURR_CHECK(!purr_has_Box3D_CollisionFilter(&w, stand[2]));
    purr_world_free(&w);
}
