#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world p, q;
static uint32_t was_number, is_number; // Of what one of the near things has, in the two worlds

static purr_entity thing(const purr_world *w, const int32_t id)
{
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Thing(w, e) && purr_get_Thing(w, e).id == id) return e;
    }
    PURR_CHECK(!"no such thing");
    return (purr_entity){0};
}

static int32_t worth(const purr_world *w, const int32_t id)
{
    const purr_store *const st = &w->purr_stores[0];
    const uint32_t of = purr_get_Thing(w, thing(w, id)).node.id, slot = (of - 1u) & PURR_STORE_MASK;
    PURR_CHECK(of && of <= st->count);
    // Column 2, after the two it has of its own: which there are
    const uint64_t *const there = (const void *)st->rcols[2][(of - 1u) >> PURR_STORE_SHIFT];
    PURR_CHECK(there[slot / 64u] >> slot % 64u & 1u);
    return *(const int32_t *)(const void *)purr_objects_read_at(st, 0u, sizeof(int32_t), of);
}

static int32_t crates(const purr_world *w)
{
    return *(const int32_t *)(const void *)purr_objects_read_at(&w->purr_stores[1], 0u, sizeof(int32_t), w->Shop.crate.id);
}

// Whether the predicted ticks stand some ticks after the second player pressed something, which the first player's machine
// couldn't know
static bool stands(const Act act, const int32_t id)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    purr_world_init(&q, 1.0f / 60.0f);
    for (int i = 0; i < 5; i++) purr_world_tick(&q);
    purr_world_copy(&p, &q);
    q.inputs[1] = (Controls){.act = act};
    for (int i = 0; i < 3; i++) {
        PURR_CHECK(purr_game_api.predict_far(&p, me, &near)); // As a session has it before each
        purr_world_tick(&p);
        purr_world_tick(&q);
        q.inputs[1] = (Controls){0};
    }
    // What's far has its last object yet, as what had it too left it
    PURR_CHECK(worth(&q, 15) == 15);
    PURR_CHECK(worth(&p, 15) == 15);
    if (act != Act_Bank) PURR_CHECK(purr_get_Thing(&p, thing(&p, 0)).told == purr_get_Thing(&q, thing(&q, 0)).told);
    was_number = purr_get_Thing(&p, thing(&p, id)).node.id;
    is_number = purr_get_Thing(&q, thing(&q, id)).node.id;
    // The shop's goes on in confirmed ticks alone, and has nothing run again
    PURR_CHECK(crates(&q) == crates(&p) + 3);
    const bool same = purr_game_api.near_same(&p, &q, &near, me);
    purr_world_free(&p);
    purr_world_free(&q);
    return same;
}

PURR_TEST(predict_objects_what_a_near_thing_has_counts)
{
    PURR_CHECK(stands(Act_None, 1));
    PURR_CHECK(!stands(Act_Node, 1));
    PURR_CHECK(!stands(Act_List, 1));
    PURR_CHECK(!stands(Act_Map, 1));
    PURR_CHECK(!stands(Act_Set, 1));
    PURR_CHECK(!stands(Act_Key, 1));
    PURR_CHECK(!stands(Act_Next, 1));
    PURR_CHECK(!stands(Act_Still, 1)); // In a page both worlds share
    PURR_CHECK(!stands(Act_Chain, 1)); // At the end of a long chain
    PURR_CHECK(!stands(Act_Bank, 1));
}

PURR_TEST(predict_objects_what_only_far_ones_have_does_not)
{
    PURR_CHECK(stands(Act_Own, 1));
}

// Which number an object has says nothing, and who has the same one does
PURR_TEST(predict_objects_go_by_who_has_them)
{
    PURR_CHECK(stands(Act_Alike, 6));
    PURR_CHECK(was_number != is_number);
    PURR_CHECK(stands(Act_Ring, 8));
    PURR_CHECK(was_number != is_number);
    PURR_CHECK(!stands(Act_Apart, 5));
    PURR_CHECK(!stands(Act_Join, 7));
    PURR_CHECK(!stands(Act_Turned, 8));
}

#ifndef OWNED
// Only values wait at the edge of the range
PURR_TEST(predict_objects_do_not_wait_at_the_edge)
{
    PURR_CHECK(stands(Act_Edge, 12));
    PURR_CHECK(!stands(Act_EdgeNode, 13));
    PURR_CHECK(!stands(Act_EdgeOther, 12));
    PURR_CHECK(!stands(Act_EdgeBoth, 13));
    PURR_CHECK(!stands(Act_EdgeSwap, 12));
}
#endif
