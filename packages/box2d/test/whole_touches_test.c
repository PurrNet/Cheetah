// What a collider of several shapes says of its touches (whole_touches.purr): Touched once for each other collider, as the
// first of its pieces touches it, and Parted once, as the last lets go, whatever comes between: what crosses from one
// piece to the next, a piece destroyed, all of them destroyed, turned off, ignored or made sensors. The same of a chain
// of segments, and of how fast one was met. A body of two colliders is told of each, and of one where the match asks for
// a body's (Physics.touchesPerBody). A match set back to a snapshot says the same.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "whole_touches.h"
#include "purr_test.h"

void b2t_forget(void);

typedef struct counts { int touched, parted, entered, left, hits; } counts;

static Heard heard(const purr_world *w, const purr_entity e)
{
    return purr_get_Heard(w, e);
}

// What two that meet heard of each other, each the same
static void both(const purr_world *w, const char *what, const purr_entity whole, const purr_entity other, const counts want)
{
    const purr_entity each[] = {whole, other};
    for (int i = 0; i < 2; i++) {
        if (!purr_entity_alive(&w->entities, each[i])) continue;
        const Heard h = heard(w, each[i]);
        const bool so = h.touched == want.touched && h.parted == want.parted && h.entered == want.entered && h.left == want.left && h.hits == want.hits;
        if (!so)
            printf("    %s, %s: %d touched, %d parted, %d entered, %d left, %d hits; not %d, %d, %d, %d, %d\n", what, i ? "the other" : "the whole",
                   h.touched, h.parted, h.entered, h.left, h.hits, want.touched, want.parted, want.entered, want.left, want.hits);
        PURR_CHECK(so && !h.twice);
        PURR_CHECK(h.touching == want.touched + want.entered - want.parted - want.left);
    }
}

static void start(purr_world *w, const bool per_body)
{
    b2t_forget();
    purr_world_init(w, 1.0f / 60.0f);
    w->Box2D_Physics.touchesPerBody = per_body;
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Lanes.tick < tick) purr_world_tick(w);
}

PURR_TEST(box2d_a_collider_of_several_pieces_touches_another_once)
{
    purr_world w = {0};
    start(&w, false);
    const Lanes *l = &w.Lanes;
    tick_to(&w, 59);
    both(&w, "crossed", l->slab, l->slider, (counts){.touched = 1});
    both(&w, "chain", l->chain, l->roller, (counts){.touched = 1});
    both(&w, "gate", l->gate, l->passer, (counts){.entered = 1});
    both(&w, "broken", l->shut, l->waiter, (counts){.touched = 1});
    both(&w, "turned", l->turned, l->stayer, (counts){.touched = 1});
    PURR_CHECK(purr_get_Box2D_Body(&w, l->slider).position.x > 5 && purr_get_Box2D_Body(&w, l->roller).position.x > 5);
    // By its first piece's entity, on both sides, and listed once by whoever asks what it touches
    const Heard rider = heard(&w, l->rider), slab = heard(&w, l->slab);
    PURR_CHECK(purr_entity_equal(rider.other, l->broken) && purr_entity_equal(rider.otherPart, l->broken) && purr_entity_equal(rider.part, l->rider));
    PURR_CHECK(purr_entity_equal(slab.part, l->slab) && purr_entity_equal(slab.otherPart, l->slider));
    PURR_CHECK(rider.seen == 1 && heard(&w, l->slider).seen == 1 && heard(&w, l->passer).seen == 1 && heard(&w, l->roller).seen == 1);
    PURR_CHECK(heard(&w, l->plate).seen == 2);
    // Its second piece goes, which one rests on alone and one beside its first
    tick_to(&w, 61);
    PURR_CHECK(!purr_entity_alive(&w.entities, l->second));
    PURR_CHECK(heard(&w, l->rider).touched == 1 && heard(&w, l->rider).parted == 0);
    PURR_CHECK(heard(&w, l->perched).parted == 1 && purr_entity_equal(heard(&w, l->perched).from, l->broken));
    PURR_CHECK(heard(&w, l->broken).touched == 2 && heard(&w, l->broken).parted == 1);
    both(&w, "off", l->shut, l->waiter, (counts){.touched = 1, .parted = 1});
    both(&w, "ignored", l->passed, l->sinker, (counts){.touched = 1, .parted = 1});
    both(&w, "turned", l->turned, l->stayer, (counts){.touched = 1}); // It goes on, as a sensor's
    both(&w, "left", l->ended, l->victim, (counts){.touched = 1, .parted = 1});
    PURR_CHECK(purr_entity_is_null(heard(&w, l->ended).from));
    tick_to(&w, 240);
    both(&w, "crossed", l->slab, l->slider, (counts){.touched = 1, .parted = 1});
    both(&w, "chain", l->chain, l->roller, (counts){.touched = 1, .parted = 1});
    both(&w, "gate", l->gate, l->passer, (counts){.entered = 1, .left = 1});
    both(&w, "ignored", l->passed, l->sinker, (counts){.touched = 2, .parted = 1}); // Its pair no longer is
    // All of it destroyed, its pieces first: one parting, from no entity
    PURR_CHECK(!purr_entity_alive(&w.entities, l->broken));
    PURR_CHECK(heard(&w, l->rider).touched == 1 && heard(&w, l->rider).parted == 1 && purr_entity_is_null(heard(&w, l->rider).from));
    both(&w, "two colliders", l->table, l->plate, (counts){.touched = 2, .hits = 2});
    both(&w, "met", l->mat, l->lander, (counts){.touched = 1, .hits = 1});
    PURR_CHECK(heard(&w, l->lander).fastest > 5);
    // Nothing is kept of the pieces that went: two of each slab but the broken one's, and the table's part
    PURR_CHECK(w.Box2D_Physics.pieces.live == 7 && w.Box2D_Physics.parts.live == 15 && purr_list_count(w.Box2D_Physics.shed) == 0);
    purr_world_free(&w);
}

PURR_TEST(box2d_touches_are_a_bodys_where_a_match_asks)
{
    purr_world w = {0};
    start(&w, true);
    const Lanes *l = &w.Lanes;
    tick_to(&w, 61);
    PURR_CHECK(heard(&w, l->rider).parted == 0 && heard(&w, l->broken).touched == 2 && heard(&w, l->broken).parted == 1);
    both(&w, "off", l->shut, l->waiter, (counts){.touched = 1, .parted = 1});
    both(&w, "left", l->ended, l->victim, (counts){.touched = 1, .parted = 1});
    tick_to(&w, 240);
    both(&w, "crossed", l->slab, l->slider, (counts){.touched = 1, .parted = 1});
    both(&w, "gate", l->gate, l->passer, (counts){.entered = 1, .left = 1});
    PURR_CHECK(heard(&w, l->rider).parted == 1 && purr_entity_is_null(heard(&w, l->rider).from));
    both(&w, "two colliders", l->table, l->plate, (counts){.touched = 1, .hits = 1});
    both(&w, "met", l->mat, l->lander, (counts){.touched = 1, .hits = 1});
    purr_world_free(&w);
}

// From before anything changes, and from the middle of a crossing after it did: the same ticks, with C's world and with
// one made from the match's image before each
PURR_TEST(box2d_a_collider_of_several_pieces_touches_the_same_from_a_snapshot)
{
    enum { TICKS = 130, FIRST = 40, SECOND = 61 };
    static uint64_t went[TICKS + 1];
    for (int per_body = 0; per_body < 2; per_body++) {
        purr_world w = {0}, saved[2] = {{0}};
        start(&w, per_body != 0);
        for (int i = 1; i <= TICKS; i++) {
            purr_world_tick(&w);
            went[i] = purr_world_hash(&w);
            if (i == FIRST) purr_world_copy(&saved[0], &w);
            if (i == SECOND) purr_world_copy(&saved[1], &w);
        }
        for (int round = 0; round < 4; round++) {
            purr_world b = {0};
            purr_world_copy(&b, &saved[round & 1]);
            for (int i = (round & 1 ? SECOND : FIRST) + 1; i <= TICKS; i++) {
                if (round >> 1) b2t_forget();
                purr_world_tick(&b);
                if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i);
                PURR_REQUIRE(purr_world_hash(&b) == went[i]);
            }
            purr_world_free(&b);
        }
        purr_world_free(&saved[0]);
        purr_world_free(&saved[1]);
        purr_world_free(&w);
    }
}
