#include "game.h"
#include "purr_test.h"

static purr_world p, q;
static purr_entity mine, other;

static void start(void)
{
    purr_world_init(&q, 1.0f / 60.0f);
    mine = purr_entity_in_slot(&q.entities, 1);
    other = purr_entity_in_slot(&q.entities, 2);
    purr_world_copy(&p, &q);
}

static bool same(void)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    purr_game_api.predict_far(&p, me, &near);
    return purr_game_api.near_same(&p, &q, &near, me);
}

static void finish(void)
{
    purr_world_free(&p);
    purr_world_free(&q);
}

static void replace(purr_entity e)
{
    purr_text_use(&q.heap, NULL);
    const Bag bag = purr_get_Bag(&q, e);
    int32_t *value = purr_list_at_mut(bag.values, 0, sizeof *value);
    PURR_REQUIRE(value);
    *value += 1;
    purr_text_use(NULL, NULL);
}

PURR_TEST(predict_lists)
{
    start();
    replace(other);
    PURR_CHECK(same());
    replace(mine); // The handle and the component page are still shared.
    PURR_CHECK(!same());
    finish();
}

PURR_TEST(predict_tasks)
{
    for (int i = 0; i < 2; i++) {
        start();
        const purr_entity e = i ? mine : other;
        Body body = purr_get_Body(&q, e);
        body.delay++;
        purr_set_Body(&q, e, body);
        purr_world_tick(&p);
        purr_world_tick(&q);
        PURR_CHECK(purr_get_Body(&q, e).delay == 0 && purr_get_Body(&p, e).delay == 0);
        PURR_CHECK(same() == !i);
        finish();
    }
}

PURR_TEST(predict_native)
{
    start();
    Body body = purr_get_Body(&q, mine);
    body.handle = 42;
    purr_set_Body(&q, mine, body);
    purr_entity_snap(&q.entities, other); // Compare live rows by key.
    PURR_CHECK(same());
    body.delay++;
    purr_set_Body(&q, mine, body);
    PURR_CHECK(!same());
    finish();
}

// The anchor of a visible child whose parent is hidden.
typedef struct anchor_entry {
    int64_t order;
    purr_entity key;
    purr_visibility_anchor value;
} anchor_entry;

static uint32_t key_hash(const void *e) { return purr_map_hash_bytes(e, sizeof(purr_entity)); }
static bool key_equal(const void *a, const void *b) { return !memcmp(a, b, sizeof(purr_entity)); }

static void anchor(purr_entity e)
{
    const purr_map_kind kind = {sizeof(anchor_entry), offsetof(anchor_entry, key), key_hash, key_hash, key_equal};
    purr_text_use(&q.heap, NULL);
    bool added;
    anchor_entry *a = purr_map_insert(&q.purr_visibility_state.anchors, &kind, &e, PURR_IN_MATCH, &added);
    PURR_REQUIRE(a && added);
    a->key = e;
    a->value.flips.x = 1;
    purr_text_use(NULL, NULL);
}

PURR_TEST(predict_visibility)
{
    start();
    anchor(other);
    PURR_CHECK(same());
    anchor(mine);
    PURR_CHECK(!same());
    finish();
    start();
    purr_set_Visibility(&q, other, (Visibility){.group = {.id = -1}});
    PURR_CHECK(same());
    purr_set_Visibility(&q, mine, (Visibility){.group = {.id = -1}});
    PURR_CHECK(!same());
    finish();
}

// What is far is left out of the predicted ticks also where a tick came out otherwise than the server's, as something hidden
// from the client has it, and was the last one predicted: with little latency, and four frames a tick
PURR_TEST(predict_far_while_waiting_for_a_repair)
{
    purr_loopback *net = purr_loopback_create(17);
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .lead = 1}, 0);
    PURR_REQUIRE(server && client);
    int ahead = 0, untagged = 0;
    for (int i = 0; i < 720; i++) {
        const double now = (i + 1) / 240.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
        const purr_client_status status = purr_client_status_of(client);
        const purr_world *w = purr_client_world(client);
        if (status.state != PURR_SESSION_CONNECTED || status.predicted_tick <= status.verified_tick) continue;
        ahead++;
        for (uint32_t j = 0; j < purr_entity_slots_used(&w->entities); j++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, j);
            untagged += purr_has_Body(w, e) && purr_get_Body(w, e).position.x > 50 && !purr_has_purr_far(w, e);
        }
    }
    PURR_CHECK(ahead > 200 && purr_client_status_of(client).repairs > 50);
    PURR_CHECK(untagged == 0);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(predict_repaired_visibility)
{
    purr_loopback *net = purr_loopback_create(17);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04});
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .lead = 2}, 0);
    PURR_REQUIRE(server && client);
    unsigned seen = 0, hidden = 0;
    for (int i = 0; i < 360; i++) {
        const double now = (i + 1) / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
        const purr_world *w = purr_client_verified_world(client);
        if (!w) continue;
        int n = 0;
        for (uint32_t j = 0; j < purr_entity_slots_used(&w->entities); j++) n += purr_has_Body(w, purr_entity_in_slot(&w->entities, j));
        seen += n == 3;
        hidden += n == 2;
    }
    const purr_client_status status = purr_client_status_of(client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && !status.resyncs);
    PURR_CHECK(seen && hidden);
    PURR_CHECK(status.near_kept > 0);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
