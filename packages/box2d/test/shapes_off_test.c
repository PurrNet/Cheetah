// Each kind of collider turned off and on again by its own `off` (shapes_off.purr): nothing meets it and no query finds
// it while it's off, whatever its filter is set to meanwhile, what rested on it hears it part and falls, another
// collider of the same entity stays, and it's back with its entity's filter. Set back to a snapshot, it plays the same.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "shapes_off.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);

static void start(purr_world *w)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Seen.tick < tick) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static float ball(purr_world *w, const int kind)
{
    const purr_entity e = *(const purr_entity *)purr_list_at(w->Seen.balls, kind, sizeof(purr_entity));
    return purr_get_Box2D_Body(w, e).position.y;
}

PURR_TEST(box2d_each_kind_of_shape_goes_off_and_comes_back)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 29);
    PURR_CHECK(w.Seen.on == 0xff && w.Seen.touched == 8 && w.Seen.parted == 0);
    for (int i = 0; i < 8; i++) PURR_CHECK(ball(&w, i) > 0.45f && ball(&w, i) < 0.55f);
    PURR_CHECK(w.Seen.laid == 0);
    tick_to(&w, 31);
    PURR_CHECK(w.Seen.on == 0 && w.Seen.parted == 8);
    tick_to(&w, 40);
    PURR_CHECK(w.Seen.laid == 1); // The part that has its body's layers, in the tick they are set
    tick_to(&w, 89);
    PURR_CHECK(w.Seen.on == 0);
    for (int i = 0; i < 8; i++) {
        const bool right = i == 6 ? ball(&w, i) > -1.55f && ball(&w, i) < -1.45f : ball(&w, i) < -2.5f; // The box is under the sixth
        if (!right) printf("    ball %d is at %g\n", i, (double)ball(&w, i));
        PURR_CHECK(right);
    }
    tick_to(&w, 91);
    PURR_CHECK(w.Seen.on == 0xff);
    purr_world_free(&w);
}

// Played again from a snapshot of each tick, with what the package kept, without, and with C's world made again
PURR_TEST(box2d_shapes_off_replays)
{
    enum { TICKS = 95 };
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        purr_world_copy(&saved[i], &w);
    }
    for (int way = 0; way < 3; way++) {
        b2t_keep(way != 1);
        for (int from = 25; from < TICKS - 1; from += from == 40 ? 45 : 1) {
            const int to = from + 8 < TICKS ? from + 8 : TICKS;
            purr_world_copy(&w, &saved[from]);
            for (int i = from + 1; i < to; i++) {
                if (way == 2) b2t_forget();
                purr_world_tick(&w);
                if (purr_world_hash(&w) != went[i]) printf("    way %d from %d: tick %d came out different\n", way, from + 1, i + 1);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    b2t_keep(true);
    for (int i = 0; i < TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}
