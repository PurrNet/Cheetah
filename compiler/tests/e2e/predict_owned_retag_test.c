#include "game.h"
#include "purr/session.h"
#include "purr_test.h"

typedef struct driver {
    uint32_t trigger_tick;
    int32_t action;
    bool fired;
} driver;

static void sample(void *user, const uint32_t tick, void *input)
{
    driver *d = user;
    int32_t act = 0;
    if (d && d->trigger_tick && tick == d->trigger_tick) {
        act = d->action;
        d->fired = true;
    }
    *(Controls *)input = (Controls){.action = act};
}

static bool find_item(const void *world_v, const int32_t kind, Item *out)
{
    const purr_world *w = world_v;
    if (!w) return false;
    for (uint32_t r = 0u; r < w->arch0_Item_Transform.count; r++) {
        const purr_entity *ent = purr_table_column(&w->arch0_Item_Transform, &purr_columns_arch0_Item_Transform,
                                                   r >> purr_columns_arch0_Item_Transform.shift, 0u);
        if (purr_row_gone(&ent[r & ((1u << purr_columns_arch0_Item_Transform.shift) - 1u)])) continue;
        const Item it = PURR_AT(w, arch0_Item_Transform, Item, r);
        if (it.kind == kind) { *out = it; return true; }
    }
    for (uint32_t r = 0u; r < w->arch2_Owner_Item_Transform.count; r++) {
        const purr_entity *ent = purr_table_column(&w->arch2_Owner_Item_Transform, &purr_columns_arch2_Owner_Item_Transform,
                                                   r >> purr_columns_arch2_Owner_Item_Transform.shift, 0u);
        if (purr_row_gone(&ent[r & ((1u << purr_columns_arch2_Owner_Item_Transform.shift) - 1u)])) continue;
        const Item it = PURR_AT(w, arch2_Owner_Item_Transform, Item, r);
        if (it.kind == kind) { *out = it; return true; }
    }
    return false;
}

typedef struct rig {
    double now;
    purr_loopback *net;
    purr_server *server;
    purr_client *clients[2];
    driver drv;
} rig;

static void rig_start(rig *r, const int32_t action)
{
    *r = (rig){0};
    r->drv.action = action;
    r->net = purr_loopback_create(61);
    // 160 ms each way keeps predicted ticks ~20 ticks ahead of verified_tick.
    purr_loopback_set_conditions(r->net, (purr_net_conditions){.latency = 0.16});
    r->server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(r->net, 1)}}, r->now);
    PURR_REQUIRE(r->server != NULL);
    for (int f = 0; f < 180; f++) {
        r->now += 1.0 / 60.0;
        purr_loopback_set_time(r->net, r->now);
        purr_server_update(r->server, r->now);
        for (uint32_t i = 0u; i < 2u; i++) {
            if (r->clients[i] || f < (int)i * 20) continue;
            r->clients[i] = purr_client_create(&(purr_client_desc){
                .game = &purr_game_api, .transport = purr_loopback_endpoint(r->net, 2u + i),
                .server = purr_loopback_address(1), .sample = sample, .user = i ? NULL : &r->drv, .lead = 2}, r->now);
            PURR_REQUIRE(r->clients[i] != NULL);
        }
        for (uint32_t i = 0u; i < 2u; i++) if (r->clients[i]) purr_client_update(r->clients[i], r->now);
    }
    const purr_client_status st = purr_client_status_of(r->clients[0]);
    PURR_REQUIRE(st.state == PURR_SESSION_CONNECTED && st.resyncs == 0u && st.predicted_tick >= st.verified_tick + 8u);
}

static void rig_step(rig *r)
{
    r->now += 1.0 / 60.0;
    purr_loopback_set_time(r->net, r->now);
    purr_server_update(r->server, r->now);
    for (uint32_t i = 0u; i < 2u; i++) purr_client_update(r->clients[i], r->now);
}

static void rig_stop(rig *r)
{
    for (uint32_t i = 0u; i < 2u; i++) purr_client_destroy(r->clients[i]);
    purr_server_destroy(r->server);
    purr_loopback_destroy(r->net);
}

PURR_TEST(predict_owned_pickup_moves_next_predicted_tick)
{
    rig r;
    rig_start(&r, 1);
    const purr_client_status before = purr_client_status_of(r.clients[0]);
    Item it = {0};
    PURR_REQUIRE(find_item(purr_client_world(r.clients[0]), 1, &it));
    const int32_t base_moved = it.moved;

    // Schedule pick-up on the next predicted tick; observe 4 predicted ticks later,
    // strictly before the server confirms trigger_tick.
    r.drv.trigger_tick = before.predicted_tick;
    for (int k = 0; k < 5; k++) rig_step(&r);
    const purr_client_status after = purr_client_status_of(r.clients[0]);
    PURR_REQUIRE(r.drv.fired);
    PURR_REQUIRE(after.verified_tick < r.drv.trigger_tick);
    PURR_REQUIRE(after.predicted_tick >= r.drv.trigger_tick + 4u);
    PURR_REQUIRE(find_item(purr_client_world(r.clients[0]), 1, &it));
    // Must advance on every predicted tick after trigger_tick (starting trigger_tick + 1).
    const int32_t want_delta = (int32_t)(after.predicted_tick - (r.drv.trigger_tick + 1u));
    PURR_CHECK(it.moved - base_moved == want_delta);
    PURR_CHECK(after.resyncs == 0u);
    rig_stop(&r);
}

PURR_TEST(predict_owned_parent_pickup_moves_next_predicted_tick)
{
    rig r;
    rig_start(&r, 2);
    const purr_client_status before = purr_client_status_of(r.clients[0]);
    Item it = {0};
    PURR_REQUIRE(find_item(purr_client_world(r.clients[0]), 2, &it));
    const int32_t base_moved = it.moved;

    r.drv.trigger_tick = before.predicted_tick;
    for (int k = 0; k < 5; k++) rig_step(&r);
    const purr_client_status after = purr_client_status_of(r.clients[0]);
    PURR_REQUIRE(r.drv.fired);
    PURR_REQUIRE(after.verified_tick < r.drv.trigger_tick);
    PURR_REQUIRE(after.predicted_tick >= r.drv.trigger_tick + 4u);
    PURR_REQUIRE(find_item(purr_client_world(r.clients[0]), 2, &it));
    const int32_t want_delta = (int32_t)(after.predicted_tick - (r.drv.trigger_tick + 1u));
    PURR_CHECK(it.moved - base_moved == want_delta);
    PURR_CHECK(after.resyncs == 0u);
    rig_stop(&r);
}

PURR_TEST(predict_owned_giveaway_stops_predicting_next_tick)
{
    rig r;
    rig_start(&r, 3);
    const purr_client_status before = purr_client_status_of(r.clients[0]);
    Item it = {0};
    PURR_REQUIRE(find_item(purr_client_world(r.clients[0]), 3, &it));
    const int32_t base_moved = it.moved;

    r.drv.trigger_tick = before.predicted_tick;
    for (int k = 0; k < 5; k++) rig_step(&r);
    const purr_client_status after = purr_client_status_of(r.clients[0]);
    PURR_REQUIRE(r.drv.fired);
    PURR_REQUIRE(after.verified_tick < r.drv.trigger_tick);
    PURR_REQUIRE(after.predicted_tick >= r.drv.trigger_tick + 4u);
    PURR_REQUIRE(find_item(purr_client_world(r.clients[0]), 3, &it));
    // Item ran on trigger_tick itself (still owned before tick), then stopped on trigger_tick + 1..end.
    PURR_CHECK(it.moved - base_moved == 1);
    PURR_CHECK(after.resyncs == 0u);
    rig_stop(&r);
}
