// What a body of several colliders says of its touches (body_touches.purr). As a match has it, once for each pair of
// colliders; and where it asks for a body's (Physics.touchesPerBody), Touched once for each other body, as the first of
// its colliders touches it, and Parted once, as the last lets go, whatever comes between: what crosses from one to the
// next, one destroyed, all of them destroyed or turned off. A sensor's are apart from a solid one's, and how fast it was
// met is told once. A match set back to a snapshot says the same.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "body_touches.h"
#include "purr_test.h"

typedef struct counts { int touched, parted, entered, left, hits; } counts;

static Heard heard(const purr_world *w, const purr_entity e)
{
    return purr_get_Heard(w, e);
}

// What two that meet heard of each other, each the same
static void both(const purr_world *w, const char *what, const purr_entity body, const purr_entity other, const counts want)
{
    const purr_entity each[] = {body, other};
    for (int i = 0; i < 2; i++) {
        if (!purr_entity_alive(&w->entities, each[i])) continue;
        const Heard h = heard(w, each[i]);
        const bool so = h.touched == want.touched && h.parted == want.parted && h.entered == want.entered && h.left == want.left && h.hits == want.hits;
        if (!so)
            printf("    %s, %s: %d touched, %d parted, %d entered, %d left, %d hits; not %d, %d, %d, %d, %d\n", what, i ? "the other" : "the body",
                   h.touched, h.parted, h.entered, h.left, h.hits, want.touched, want.parted, want.entered, want.left, want.hits);
        PURR_CHECK(so);
    }
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Lanes.tick < tick) purr_world_tick(w);
}

PURR_TEST(box3d_touches_are_a_bodys_where_a_match_asks)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    w.Box3D_Physics.touchesPerBody = true;
    const Lanes *l = &w.Lanes;
    tick_to(&w, 59);
    both(&w, "crossed", l->floor, l->slider, (counts){.touched = 1});
    both(&w, "gate", l->gate, l->passer, (counts){.entered = 1});
    both(&w, "broken", l->broken, l->rider, (counts){.touched = 1});
    PURR_CHECK(purr_get_Box3D_Body(&w, l->slider).position.x > 5);
    tick_to(&w, 61);
    PURR_CHECK(!purr_entity_alive(&w.entities, l->second));
    both(&w, "broken", l->broken, l->rider, (counts){.touched = 1}); // On its first still
    both(&w, "off", l->shut, l->waiter, (counts){.touched = 1, .parted = 1});
    both(&w, "left", l->ended, l->victim, (counts){.touched = 1, .parted = 1});
    PURR_CHECK(purr_entity_is_null(heard(&w, l->ended).from));
    tick_to(&w, 240);
    both(&w, "crossed", l->floor, l->slider, (counts){.touched = 1, .parted = 1});
    both(&w, "gate", l->gate, l->passer, (counts){.entered = 1, .left = 1});
    both(&w, "broken", l->broken, l->rider, (counts){.touched = 1, .parted = 1});
    PURR_CHECK(purr_entity_is_null(heard(&w, l->rider).from));
    both(&w, "met", l->mat, l->lander, (counts){.touched = 1, .hits = 1});
    both(&w, "solid and sensor", l->post, l->guest, (counts){.touched = 1, .entered = 1, .hits = 1});
    PURR_CHECK(heard(&w, l->lander).fastest > 5);
    purr_world_free(&w);
}

PURR_TEST(box3d_touches_are_each_colliders_as_a_match_has_them)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    const Lanes *l = &w.Lanes;
    tick_to(&w, 240);
    both(&w, "crossed", l->floor, l->slider, (counts){.touched = 3, .parted = 3});
    both(&w, "gate", l->gate, l->passer, (counts){.entered = 2, .left = 2});
    both(&w, "broken", l->broken, l->rider, (counts){.touched = 2, .parted = 2});
    both(&w, "met", l->mat, l->lander, (counts){.touched = 2, .hits = 2});
    purr_world_free(&w);
}

// From before anything changes, and from after it did: the same ticks
PURR_TEST(box3d_touches_of_bodies_are_the_same_from_a_snapshot)
{
    enum { TICKS = 130, FIRST = 40, SECOND = 61 };
    static uint64_t went[TICKS + 1];
    purr_world w = {0}, saved[2] = {{0}};
    purr_world_init(&w, 1.0f / 60.0f);
    w.Box3D_Physics.touchesPerBody = true;
    for (int i = 1; i <= TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        if (i == FIRST) purr_world_copy(&saved[0], &w);
        if (i == SECOND) purr_world_copy(&saved[1], &w);
    }
    for (int from = 0; from < 2; from++) {
        purr_world b = {0};
        purr_world_copy(&b, &saved[from]);
        for (int i = (from ? SECOND : FIRST) + 1; i <= TICKS; i++) {
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    from %d: tick %d came out different\n", from ? SECOND : FIRST, i);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
        purr_world_free(&saved[from]);
    }
    purr_world_free(&w);
}
