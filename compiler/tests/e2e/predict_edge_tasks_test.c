#include "game.h"
#include "purr_test.h"

static purr_world p, q;

// Whether the predicted ticks stand some ticks after the second player pressed something, which the first player's machine
// couldn't know. `rows`: whether the things themselves came out the same, so that only a task can differ
static bool stands(const Act act, const int thing, const bool rows)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    purr_world_init(&q, 1.0f / 60.0f);
    for (int i = 0; i < 5; i++) purr_world_tick(&q);
    purr_world_copy(&p, &q);
    PURR_CHECK(purr_game_api.predict_far(&p, me, &near));
    PURR_CHECK(purr_players_has(&near, 0) && !purr_players_has(&near, 1));
    q.inputs[1] = (Controls){.act = act, .thing = thing};
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&p);
        purr_world_tick(&q);
        q.inputs[1] = (Controls){0};
    }
    for (uint32_t i = 0; rows && i < purr_entity_slots_used(&q.entities); i++) {
        const purr_entity e = purr_entity_in_slot(&q.entities, i);
        if (!purr_has_Thing(&q, e)) continue;
        const Thing was = purr_get_Thing(&p, e), is = purr_get_Thing(&q, e);
        PURR_CHECK(was.told == is.told && was.nap == is.nap && was.stop == is.stop);
    }
    const bool same = purr_game_api.near_same(&p, &q, &near, me);
    purr_world_free(&p);
    purr_world_free(&q);
    return same;
}

PURR_TEST(predict_edge_what_a_task_holds_waits)
{
    PURR_CHECK(stands(Act_None, 0, true));
    PURR_CHECK(stands(Act_Tell, 1, true));
    PURR_CHECK(stands(Act_Nap, 1, true)); // When it goes on next
    PURR_CHECK(stands(Act_Tell, 3, true)); // Far, as ever
    PURR_CHECK(stands(Act_Nap, 3, true));
}

PURR_TEST(predict_edge_tasks_of_nearer_things_do_not)
{
    PURR_CHECK(!stands(Act_Tell, 0, true));
    PURR_CHECK(!stands(Act_Tell, 2, true));
    PURR_CHECK(!stands(Act_Nap, 0, true));
    PURR_CHECK(!stands(Act_Nap, 2, true));
}

// Only what a task holds: not that there is one
PURR_TEST(predict_edge_an_ended_task_does_not_wait)
{
    PURR_CHECK(!stands(Act_Stop, 1, false));
    PURR_CHECK(stands(Act_Stop, 3, false));
}
