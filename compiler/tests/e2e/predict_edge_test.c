#include "game.h"
#include "purr_test.h"

static purr_world p, q;
static Controls before[4]; // What all press in the tick before, as to own something
static Controls also;      // ...and the first player beside `its`

// Whether the predicted ticks stand after one where the second player pressed something, which the first player's machine
// couldn't know. What `known` pressed, both know.
static bool stands_after(const uint32_t known, const Controls its, const Controls pressed)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    purr_world_init(&q, 1.0f / 60.0f);
    memcpy(q.inputs, before, sizeof before);
    purr_world_tick(&q);
    memset(q.inputs, 0, sizeof before);
    q.inputs[0] = also;
    q.inputs[known] = its;
    purr_world_copy(&p, &q);
    PURR_CHECK(purr_game_api.predict_far(&p, me, &near));
    PURR_CHECK(purr_players_has(&near, 0) && !purr_players_has(&near, 1));
    for (uint32_t i = 2; i < 4; i++) PURR_CHECK(purr_players_has(&near, i) == (before[i].act == Act_Own));
    q.inputs[1] = pressed;
    purr_world_tick(&p);
    purr_world_tick(&q);
    const bool same = purr_game_api.near_same(&p, &q, &near, me);
    purr_world_free(&p);
    purr_world_free(&q);
    return same;
}

static bool stands_beside(const Controls mine, const Act act, const int thing)
{
    return stands_after(0, mine, (Controls){.act = act, .thing = thing});
}

static bool stands(const Act act, const int thing)
{
    return stands_beside((Controls){0}, act, thing);
}

static bool stands_moved(const int thing, const float x, const float y)
{
    return stands_after(0, (Controls){0}, (Controls){.act = Act_Move, .thing = thing, .by = {x, y}});
}

static Controls own(const int thing, const int to)
{
    return (Controls){.act = Act_Own, .thing = thing, .to = to};
}

PURR_TEST(predict_edge_values_wait)
{
    PURR_CHECK(stands(Act_None, 0));
    PURR_CHECK(stands(Act_Push, 1));
    PURR_CHECK(stands(Act_Push, 2));
    PURR_CHECK(stands(Act_List, 1));
    PURR_CHECK(stands(Act_Push, 4)); // Far, as ever
}

PURR_TEST(predict_edge_ends_where_it_should)
{
    PURR_CHECK(!stands(Act_Push, 3));
    PURR_CHECK(!stands(Act_List, 3));
    PURR_CHECK(stands_moved(2, 0.0f, -0.08f));
    PURR_CHECK(!stands_moved(2, 0.0f, 0.08f)); // At the edge only as it was predicted
    PURR_CHECK(!stands_moved(3, 0.08f, 0.0f)); // ...and only as it was confirmed
    PURR_CHECK(stands_moved(5, -0.08f, 0.0f));
    PURR_CHECK(!stands_moved(5, 0.08f, 0.0f)); // Out of the range
}

// A hundredth of the range at most from where it was predicted
PURR_TEST(predict_edge_only_what_is_close_waits)
{
    PURR_CHECK(stands_moved(1, 0.09f, 0.0f));
    PURR_CHECK(stands_moved(1, 0.0f, -0.09f));
    PURR_CHECK(!stands_moved(1, 0.11f, 0.0f));
    PURR_CHECK(!stands_moved(1, 0.0f, -0.11f));
    PURR_CHECK(!stands_moved(1, 0.08f, 0.08f));
    PURR_CHECK(!stands_moved(1, -0.3f, 5.0f));
}

PURR_TEST(predict_edge_only_values_wait)
{
    PURR_CHECK(!stands(Act_Kill, 1));
    PURR_CHECK(!stands(Act_Mark, 1));
    PURR_CHECK(!stands_after(0, (Controls){0}, own(1, 1)));
    PURR_CHECK(!stands_after(0, (Controls){0}, own(1, 0)));
    PURR_CHECK(!stands(Act_Lay, 0)); // One more of them
    PURR_CHECK(!stands(Act_Order, 0)); // A singleton
}

PURR_TEST(predict_edge_own_things_never_wait)
{
    PURR_CHECK(!stands(Act_Push, 0));
    before[1] = own(1, 0); // What was at the edge
    PURR_CHECK(stands(Act_None, 0));
    PURR_CHECK(!stands(Act_Push, 1));
    PURR_CHECK(!stands_beside((Controls){.act = Act_Lay}, Act_Push, 1));
    before[1] = (Controls){0};
}

// What another owns waits, but not whose it is, nor what is given to one nothing near was of: what they press counts from then
// on. In a tick where something came to be too, where rows are compared by key
PURR_TEST(predict_edge_others_things)
{
    const Controls push = {.act = Act_Push, .thing = 1}, lay = {.act = Act_Lay};
    before[2] = own(1, 2);
    before[3] = own(2, 3);
    PURR_CHECK(stands_after(0, lay, (Controls){0}));
    PURR_CHECK(stands_after(0, (Controls){0}, push));
    PURR_CHECK(stands_after(0, lay, push));
    PURR_CHECK(!stands_after(0, (Controls){0}, own(1, 3)));
    PURR_CHECK(!stands_after(0, lay, own(1, 3)));
    PURR_CHECK(stands_after(3, own(1, 3), push)); // Both know of it
    before[3] = (Controls){0}; // Who had nothing near
    PURR_CHECK(!stands_after(2, own(1, 3), push));
    PURR_CHECK(!stands_after(2, own(1, 3), (Controls){0}));
    also = lay;
    PURR_CHECK(stands_after(2, own(1, 2), push));
    PURR_CHECK(!stands_after(2, own(1, 3), push));
    PURR_CHECK(!stands_after(2, own(1, 3), (Controls){0}));
    also = (Controls){0};
    memset(before, 0, sizeof before);
}

// In a tick where something came to be, rows are compared by key
PURR_TEST(predict_edge_beside_a_birth)
{
    const Controls lay = {.act = Act_Lay};
    PURR_CHECK(stands_beside(lay, Act_None, 0));
    PURR_CHECK(stands_beside(lay, Act_Push, 1));
    PURR_CHECK(stands_beside(lay, Act_List, 1));
    PURR_CHECK(!stands_beside(lay, Act_Push, 3));
    PURR_CHECK(!stands_beside(lay, Act_List, 3));
    PURR_CHECK(!stands_beside(lay, Act_Push, 0));
    PURR_CHECK(!stands_beside(lay, Act_Mark, 1));
    PURR_CHECK(!stands_after(0, lay, own(1, 1)));
    PURR_CHECK(!stands_beside(lay, Act_Kill, 1));
}

static void still(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

// Pushes what's at the edge and what's just inside it in turn
static void push(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = (Controls){0};
    if (tick > 120 && tick % 37 == 0) *(Controls *)input = (Controls){.act = Act_Push, .thing = tick % 2 ? 1 : 3};
}

static int pushes(const void *world, const int id)
{
    const purr_world *w = world;
    for (uint32_t i = 0; w && i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Thing(w, e) && purr_get_Thing(w, e).id == id) return purr_get_Thing(w, e).pushes;
    }
    return -1;
}

// In a match: what waited is right within a quarter of a second, and what's inside the edge in the same frame
PURR_TEST(predict_edge_is_right_after_the_rebuild)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(5);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.1});
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    purr_client *clients[2] = {0};
    int waited = 0, lagged = 0, most = 0, pushed[2] = {0}, frames = 0;
    for (int f = 0; f < 1500; f++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        if (f % 30 == 0 && f / 30 < 2) {
            clients[f / 30] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + (uint32_t)f / 30u),
                .server = purr_loopback_address(1), .sample = f ? push : still, .lead = 2}, now);
        }
        for (int i = 0; i < 2; i++) if (clients[i]) purr_client_update(clients[i], now);
        purr_server_update(server, now);
        const purr_client_status s = purr_client_status_of(clients[0]);
        if (s.state != PURR_SESSION_CONNECTED || s.predicted_tick <= s.verified_tick) continue;
        const void *shown = purr_client_world(clients[0]), *known = purr_client_verified_world(clients[0]);
        frames++;
        PURR_CHECK(pushes(shown, 3) == pushes(known, 3));
        pushed[0] = pushes(known, 1);
        pushed[1] = pushes(known, 3);
        lagged = pushes(shown, 1) == pushed[0] ? 0 : lagged + 1;
        if (lagged > most) most = lagged;
        waited += lagged == 1;
    }
    PURR_CHECK(frames > 1000 && pushed[0] > 10 && pushed[1] > 10);
    PURR_CHECK(waited > pushed[0] / 2); // Unless it came with the rebuild
    PURR_CHECK(most <= 15);
    for (int i = 0; i < 2; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED && !s.resyncs && !s.world_resends);
        purr_client_destroy(clients[i]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
