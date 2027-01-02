#include "game.h"
#include "purr/hosting.h"
#include "purr/shard_client.h"
#include "purr/shard_coordinator.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <stdlib.h>
#include <string.h>

// e2e/shards_players.purr: a player's machine (purr/shard_client.h) joins the
// world at the root and follows its avatar from shard to shard as it walks
// right across the border at x = 0, playing in whichever owns it.

static purr_loopback *net;
static purr_shards *shards;
static purr_shard_client *player;
static double now;
static double walk_until;

static void transports(void *user, const uint32_t shard, purr_transport out[2])
{
    (void)user;
    out[0] = purr_loopback_endpoint(net, 10u + shard);
}

static bool reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)user;
    (void)match;
    *transport = purr_loopback_endpoint(net, 100u + shard);
    *server = purr_loopback_address(10u + shard);
    return true;
}

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){.move = {now < walk_until ? 1.0f : 0.0f, 0.0f}};
}

// The avatar as the shards that own it have it: how many own it, and where
static int owners(purr_entity *found, Avatar *avatar)
{
    int count = 0;
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        if (!w) continue;
        for (uint32_t index = 0; index < w->entities.next_unused; index++) {
            if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
                index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
                continue;
            }
            const purr_entity e = purr_entity_in_slot(&w->entities, index);
            if (purr_entity_is_null(e) || !purr_has_Avatar(w, e) || purr_has_purr_ghost(w, e)) continue;
            *found = e;
            *avatar = purr_get_Avatar(w, e);
            count++;
        }
    }
    return count;
}

static void run(const double seconds)
{
    const double until = now + seconds;
    while (now < until) {
        now += 1.0 / 120.0;
        purr_loopback_set_time(net, now);
        purr_shards_update(shards, now);
        purr_shard_client_update(player, now);
        purr_entity e;
        Avatar a;
        PURR_CHECK(owners(&e, &a) <= 1); // Never two shards' at once
    }
}

// A shard sends what changed of a tree another holds a ghost of, against the
// bytes it last sent it, which the other's ghost packs to. One whose base isn't
// those asks for the tree whole (STALE); one whose base is takes the changes.
static void each_tree(void *context, const purr_entity e, const uint8_t *data, const uint32_t size)
{
    purr_writer *found = context;
    uint64_t birth, lineage;
    memcpy(&birth, data + 8, sizeof birth); // The tree's count, the root's record's size, then its handle
    memcpy(&lineage, data + 16, sizeof lineage);
    if (found->size || e.birth != birth || e.lineage != lineage) return;
    purr_write_bytes(found, data, size);
}

static uint32_t stale_asks(const purr_world *w)
{
    uint32_t size = 0, asks = 0;
    uint8_t *outbox = purr_game_api.shards->outbox(w, &size);
    purr_reader r = {outbox, size, 0, false};
    purr_shard_outgoing m;
    while (purr_shard_next_outgoing(&r, &m)) asks += m.data[0] == PURR_SHARD_STALE;
    free(outbox);
    return asks;
}

PURR_TEST(shards_send_what_changed_of_a_ghost_against_what_it_was)
{
    now = 0;
    walk_until = 0;
    net = purr_loopback_create(3);
    const purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                                .split = {2, 1, 1}, .transports = transports};
    shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    for (int i = 0; i < 240; i++) {
        now += 1.0 / 120.0;
        purr_shards_update(shards, now);
    }
    // The marker near the border: the right's, and a ghost of it on the left
    purr_world *left = (purr_world *)(uintptr_t)purr_shards_world(shards, 1);
    const purr_world *right = purr_shards_world(shards, 2);
    PURR_REQUIRE(left != NULL && right != NULL);
    purr_entity near = {0};
    for (uint32_t index = 0; index < left->entities.next_unused; index++) {
        const purr_entity e = purr_entity_in_slot(&left->entities, index);
        if (!purr_entity_is_null(e) && purr_has_Marker(left, e) && purr_has_purr_ghost(left, e)) near = e;
    }
    PURR_REQUIRE(!purr_entity_is_null(near));
    // Its bytes as the right sends them: what the left's ghost is
    purr_writer tree = {.grows = true};
    purr_game_api.shards->border(right, &(purr_shard_box){{-1e9, -1e9, -1e9}, {1e9, 1e9, 1e9}}, each_tree, &tree);
    PURR_REQUIRE(tree.size > 0);
    // Where it is, in those bytes
    uint32_t at = 0;
    const Marker marker = purr_get_Marker(left, near);
    while (at + sizeof marker.position <= tree.size && memcmp(tree.data + at, &marker.position, sizeof marker.position) != 0) at++;
    PURR_REQUIRE(at + sizeof marker.position <= tree.size);
    // From (3, 0) to (3.5, 1): runs of 8 bytes the same and bytes that changed, 7 or more of them with the rest after
    const uint8_t moved[] = {0, 0, 0x20, 0, 0, 0, 0x80, 0x3F};
    enum { NOTHING, MOVED, WRONG_BASE, SAME_PAST_END, CHANGED_PAST_END, MORE_PAST_END, CUT_SHORT, STILL, CASES };
    uint32_t asked = stale_asks(left);
    for (int which = 0; which < CASES; which++) {
        uint8_t runs_bytes[32], bytes[96];
        purr_writer runs = {runs_bytes, sizeof runs_bytes, 0, false, false}, m = {bytes, sizeof bytes, 0, false, false};
        if (which == MOVED || which == WRONG_BASE) {
            purr_write_varint(&runs, at << 3u | 7u);
            purr_write_varint(&runs, 1u);
            purr_write_bytes(&runs, moved, sizeof moved);
        } else if (which == SAME_PAST_END) {
            purr_write_varint(&runs, (tree.size + 1u) << 3u);
        } else if (which == CHANGED_PAST_END) {
            purr_write_varint(&runs, (tree.size - 1u) << 3u | 2u);
            purr_write_bytes(&runs, moved, 2u);
        } else if (which == MORE_PAST_END) {
            purr_write_varint(&runs, 7u);
            purr_write_varint(&runs, UINT32_MAX);
        } else if (which == CUT_SHORT) {
            purr_write_varint(&runs, at << 3u | 4u);
            purr_write_bytes(&runs, moved, 3u);
        }
        purr_shard_header(&m, PURR_SHARD_GHOSTS, 2u, 0u);
        purr_write_u32(&m, 1u);
        purr_write_varint(&m, runs.size + 1u); // What changed of it
        purr_write_varint64(&m, near.birth);
        purr_write_u64(&m, near.lineage);
        purr_write_u64(&m, purr_hash(tree.data, tree.size) + (uint64_t)(which == WRONG_BASE));
        purr_write_bytes(&m, runs.data, runs.size);
        purr_write_u32(&m, 0u); // No drops
        purr_write_u8(&m, 0u);  // No singletons
        PURR_REQUIRE(!runs.overflow && !m.overflow);
        PURR_CHECK(purr_game_api.shards->receive(left, bytes, m.size));
        PURR_CHECK(purr_has_purr_ghost(left, near));
        // Asked whole for a base it doesn't hold and for runs that don't fit it, and then nothing of them is taken
        const uint32_t asks = stale_asks(left);
        PURR_CHECK(asks == asked + (uint32_t)(which > MOVED && which < STILL)); // The last: every byte of it is as it was after MOVED
        asked = asks;
        const Marker now_marker = purr_get_Marker(left, near);
        PURR_CHECK(now_marker.position.x == (which == NOTHING ? 3.0f : 3.5f) && now_marker.position.y == (which == NOTHING ? 0.0f : 1.0f));
        if (which == MOVED) { // What it holds from now on
            for (uint32_t k = 0; k < sizeof moved; k++) tree.data[at + k] ^= moved[k];
        }
    }
    free(tree.data);
    purr_shards_destroy(shards);
    purr_loopback_destroy(net);
}

PURR_TEST(shards_a_player_follows_their_avatar_across_borders)
{
    now = 0;
    walk_until = 0;
    net = purr_loopback_create(3);
    const purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                                .split = {2, 1, 1}, .transports = transports};
    shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    const purr_shard_client_desc pd = {
        .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100u), .server = purr_loopback_address(10u),
                   .sample = sample, .lead = 2},
        .reach = reach,
    };
    player = purr_shard_client_create(&pd, now);
    PURR_REQUIRE(player != NULL);

    // It joins at the root, which spawns its avatar; the avatar goes to the
    // left region, and its machine's home with it
    run(2.0);
    purr_entity e;
    Avatar a;
    PURR_CHECK(owners(&e, &a) == 1);
    PURR_CHECK(purr_shard_client_home_shard(player) == 1);
    const purr_player_id id = purr_client_status_of(purr_shard_client_home(player)).player;
    PURR_CHECK(id.id != 0);

    // Walking right for four seconds: across the border at x = 0, into the right region
    walk_until = now + 4.0;
    run(6.0);
    PURR_CHECK(owners(&e, &a) == 1);
    PURR_CHECK(purr_shard_client_home_shard(player) == 2);
    PURR_CHECK(purr_shard_client_moves(player) >= 2);
    // Its input moved it the whole way, whichever shard had it
    PURR_CHECK(a.position.x > 18.0f && a.position.x < 21.0f);
    PURR_CHECK(a.moved >= 230 && a.moved <= 250);
    // The same player on every shard it was in, and every world as its shard's
    for (uint32_t i = 0; i < 3; i++) {
        const purr_client *c = purr_shard_client_session(player, i);
        if (!c) continue;
        const purr_client_status status = purr_client_status_of(c);
        PURR_CHECK(status.player.id == id.id);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
    }
    const purr_client_status home = purr_client_status_of(purr_shard_client_home(player));
    PURR_CHECK(home.state == PURR_SESSION_CONNECTED);
    // The setting its avatar's code wrote on the right is the world's: the root took it, and every shard has it
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        if (w) PURR_CHECK(w->Tuning.speed == 2.0f);
    }

    purr_shard_client_destroy(player);
    purr_shards_destroy(shards);
    purr_loopback_destroy(net);
}

// A host of its own that says each shard's match as it starts it, which a
// player's machine needs to reach the shard
static purr_server *matched[16];

static purr_server *matched_start(void *user, const uint32_t shard, const purr_server_desc *desc, uint64_t *match)
{
    (void)user;
    if (shard >= 16u) return NULL;
    *match = 1000u + shard;
    return matched[shard] = purr_server_create(desc, now);
}

static void matched_stop(void *user, const uint32_t shard, const uint64_t match)
{
    (void)user;
    (void)match;
    purr_server_destroy(matched[shard]);
    matched[shard] = NULL;
}

static bool matched_reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport, purr_address *server)
{
    return match && reach(user, shard, match, transport, server);
}

static void sample_left(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){.move = {now < walk_until ? -1.0f : 0.0f, 0.0f}};
}

static void matched_run(const double until)
{
    while (now < until) {
        now += 1.0 / 120.0;
        purr_loopback_set_time(net, now);
        purr_shards_update(shards, now);
        for (uint32_t i = 0; i < 16u; i++) {
            if (matched[i]) purr_server_update(matched[i], now);
        }
        purr_shard_client_update(player, now);
    }
}

// A region splits beside a player who stays where they are: their route names
// the new shard before its host has said its match, and again once it has
PURR_TEST(shards_a_player_beside_a_new_border_reaches_the_new_shard)
{
    now = 0;
    walk_until = 0.2; // Just to the left of where they come in, at x = -12
    net = purr_loopback_create(3);
    const purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}}, .split = {1, 1, 1},
                                .most_entities = 3, .transports = transports, .host_start = matched_start, .host_stop = matched_stop};
    shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    const purr_shard_client_desc pd = {
        .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100u), .server = purr_loopback_address(10u),
                   .sample = sample_left, .lead = 2},
        .reach = matched_reach,
    };
    player = purr_shard_client_create(&pd, now);
    PURR_REQUIRE(player != NULL);
    matched_run(4.0);
    const uint32_t before = purr_shards_count(shards);
    // Two more avatars are one too many for its region, which splits between them and the first
    purr_client *others[2];
    for (uint32_t i = 0; i < 2u; i++) {
        others[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 120u + i),
                                                           .server = purr_loopback_address(10u), .sample = sample_left, .lead = 2}, now);
        PURR_REQUIRE(others[i] != NULL);
    }
    walk_until = now + 0.4; // Far enough left that a region fits beside them
    while (now < 8.0) {
        for (uint32_t i = 0; i < 2u; i++) purr_client_update(others[i], now);
        matched_run(now + 1.0 / 240.0);
    }
    PURR_CHECK(purr_shards_count(shards) == before + 1u);
    const purr_client *c = purr_shard_client_session(player, before);
    PURR_CHECK(c != NULL && purr_client_status_of(c).state == PURR_SESSION_CONNECTED);

    for (uint32_t i = 0; i < 2u; i++) purr_client_destroy(others[i]);
    purr_shard_client_destroy(player);
    purr_shards_destroy(shards);
    purr_loopback_destroy(net);
}

// A machine whose player stays on the left watches an area on the right
// (Session.Watch): it follows the right region's shard too, and its views draw
// every marker once, the one near the border from the shard that owns it, not
// from the copy the left one holds. Watching no more, it lets that shard go.
static purr_local local;
static purr_views views;
static purr_devices devices;
static purr_event_log heard; // What the shards it follows sent, for its local handlers

static Sight frame(void)
{
    purr_view_worlds more[PURR_SESSION_VIEWS];
    uint32_t ids[PURR_SESSION_VIEWS];
    const uint32_t n = purr_shard_client_views(player, more, ids, PURR_SESSION_VIEWS);
    purr_frame_shards(more, n);
    purr_local_events(&local, &heard);
    const purr_view_worlds home = purr_client_view(purr_shard_client_home(player));
    purr_views_begin(&views, &devices);
    purr_frame(home.current, home.previous, home.alpha, home.verified, home.verified_previous, home.verified_alpha, &local,
               &views);
    purr_shard_client_mark_presented(player);
    // What its views asked of the session: the area to watch, as a host hands it over
    purr_session_request request;
    purr_start start;
    while (purr_local_take_request(&local, &request, &start)) {
        if (request.kind == PURR_REQUEST_WATCH) purr_shard_client_watch(player, &request.area);
        if (request.kind == PURR_REQUEST_UNWATCH) purr_shard_client_watch(player, NULL);
    }
    return local.Sight;
}

static void steer_sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    *(Controls *)input = (Controls){.move = *(const purr_float2 *)user};
}

PURR_TEST(shards_a_home_kick_is_not_hidden_by_a_healthy_neighbour)
{
    now = walk_until = 0;
    net = purr_loopback_create(27);
    shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60,
        .world = {{-40, -10, 0}, {40, 10, 0}}, .split = {2, 1, 1}, .transports = transports}, now);
    PURR_REQUIRE(shards);
    player = purr_shard_client_create(&(purr_shard_client_desc){
        .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100),
            .server = purr_loopback_address(10), .sample = sample, .lead = 2}, .reach = reach}, now);
    PURR_REQUIRE(player); run(3);
    purr_shard_client_watch(player, &(purr_shard_box){{20, -5, 0}, {35, 5, 0}}); run(2);
    const uint32_t home = purr_shard_client_home_shard(player);
    PURR_REQUIRE(home == 1 && purr_shard_client_session(player, 2));
    PURR_REQUIRE(purr_client_status_of(purr_shard_client_session(player, 2)).state == PURR_SESSION_CONNECTED);
    const purr_player_id id = purr_client_status_of(purr_shard_client_home(player)).player;
    purr_server_kick(purr_shards_server(shards, home), id, "removed"); run(2);
    const purr_client_status status = purr_client_status_of(purr_shard_client_home(player));
    PURR_CHECK(status.state == PURR_SESSION_OFFLINE && status.reason == PURR_DISCONNECT_KICKED);
    PURR_CHECK(strcmp(status.message, "removed") == 0);
    PURR_CHECK(purr_shard_client_home_shard(player) == home);
    purr_shard_client_destroy(player); purr_shards_destroy(shards); purr_loopback_destroy(net);
}

PURR_TEST(shards_recovery_reserves_admitted_player_slots_for_their_cookies)
{
    purr_loopback *wire = purr_loopback_create(91);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api,
        .transports = {purr_loopback_endpoint(wire, 10)}, .tick_rate = 60}, 0);
    PURR_REQUIRE(server);
    for (int p = 0; p < 4; p++) PURR_REQUIRE(purr_server_admit(server, purr_player_from_index(p), 100u + (uint64_t)p));
    purr_client *stranger = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
        .transport = purr_loopback_endpoint(wire, 100), .server = purr_loopback_address(10)}, 0);
    PURR_REQUIRE(stranger);
    for (unsigned frame = 1; frame <= 120; frame++) {
        const double seconds = frame / 120.0;
        purr_loopback_set_time(wire, seconds); purr_server_update(server, seconds); purr_client_update(stranger, seconds);
    }
    const purr_client_status refused = purr_client_status_of(stranger);
    PURR_CHECK(refused.state == PURR_SESSION_OFFLINE && refused.reason == PURR_DISCONNECT_FULL);
    PURR_CHECK(refused.message[0] && strcmp(refused.message, purr_disconnect_sentence(PURR_DISCONNECT_FULL)) == 0);
    purr_client_destroy(stranger);
    purr_client *returning = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
        .transport = purr_loopback_endpoint(wire, 101), .server = purr_loopback_address(10), .cookie = 100}, 1);
    PURR_REQUIRE(returning);
    for (unsigned frame = 121; frame <= 240; frame++) {
        const double seconds = frame / 120.0;
        purr_loopback_set_time(wire, seconds); purr_server_update(server, seconds); purr_client_update(returning, seconds);
    }
    const purr_client_status restored = purr_client_status_of(returning);
    PURR_CHECK(restored.state == PURR_SESSION_CONNECTED && restored.player.id == 1 && restored.cookie == 100);
    purr_server_unadmit(server, purr_player_from_index(3));
    PURR_CHECK(purr_server_admit(server, purr_player_from_index(3), 200));
    PURR_CHECK(purr_server_cookie(server, purr_player_from_index(3)) == 200);
    purr_server_unadmit(server, purr_player_from_index(3));
    stranger = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
        .transport = purr_loopback_endpoint(wire, 102), .server = purr_loopback_address(10)}, 2);
    PURR_REQUIRE(stranger);
    for (unsigned frame = 241; frame <= 360; frame++) {
        const double seconds = frame / 120.0;
        purr_loopback_set_time(wire, seconds); purr_server_update(server, seconds);
        purr_client_update(returning, seconds); purr_client_update(stranger, seconds);
    }
    const purr_client_status reused = purr_client_status_of(stranger);
    PURR_CHECK(reused.state == PURR_SESSION_CONNECTED && reused.player.id == 4 && reused.cookie != 103);
    PURR_CHECK(purr_client_status_of(returning).cookie == 100);
    purr_client_destroy(stranger); purr_client_destroy(returning); purr_server_destroy(server); purr_loopback_destroy(wire);
}

// How many avatars the world has, on every shard, and how many of them were made for a player who returned
static void count_avatars(uint32_t *all, uint32_t *returned)
{
    *all = *returned = 0;
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        for (uint32_t index = 0; w && index < w->entities.next_unused; index++) {
            if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
                index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
                continue;
            }
            const purr_entity e = purr_entity_in_slot(&w->entities, index);
            if (purr_entity_is_null(e) || !purr_has_Avatar(w, e) || purr_has_purr_ghost(w, e)) continue;
            ++*all;
            *returned += purr_get_Avatar(w, e).returned;
        }
    }
}

static void update_for(const double seconds)
{
    for (const double until = now + seconds; now < until;) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_shards_update(shards, now);
        if (player) purr_shard_client_update(player, now);
    }
}

// A player who left a sharded world comes back to it as themselves, in their number, and its root says they were here;
// from a checkpoint of it too, which knows who left, and not only who was in it. Somebody new is new.
PURR_TEST(shards_a_player_who_left_the_world_returns_as_themselves)
{
    for (int saved = 0; saved < 2; saved++) {
        now = walk_until = 0;
        net = purr_loopback_create(29);
        const purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                                    .split = {2, 1, 1}, .transports = transports};
        shards = purr_shards_create(&d, now);
        PURR_REQUIRE(shards != NULL);
        purr_shard_client_desc pd = {
            .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100u),
                       .server = purr_loopback_address(10u), .sample = sample, .lead = 2},
            .reach = reach,
        };
        player = purr_shard_client_create(&pd, now);
        PURR_REQUIRE(player != NULL);
        update_for(2.0);
        const purr_client_status first = purr_client_status_of(purr_shard_client_home(player));
        PURR_REQUIRE(first.state == PURR_SESSION_CONNECTED && first.cookie != 0);
        uint32_t all, returned;
        count_avatars(&all, &returned);
        PURR_CHECK(all == 1 && returned == 0);
        purr_shard_client_destroy(player);
        player = NULL;
        update_for(22.0); // On no shard for as long as it has to come back: it left the world
        if (saved) {
            uint32_t size = 0;
            uint8_t *bytes = purr_shards_save(shards, &size);
            PURR_REQUIRE(bytes != NULL);
            purr_shards_destroy(shards);
            shards = purr_shards_load(&d, bytes, size, now);
            free(bytes);
            PURR_REQUIRE(shards != NULL);
            update_for(0.5);
        }
        pd.client.transport = purr_loopback_endpoint(net, 100u);
        pd.client.cookie = first.cookie;
        player = purr_shard_client_create(&pd, now);
        PURR_REQUIRE(player != NULL);
        update_for(2.0);
        const purr_client_status back = purr_client_status_of(purr_shard_client_home(player));
        PURR_CHECK(back.state == PURR_SESSION_CONNECTED && back.player.id == first.player.id && back.cookie == first.cookie);
        PURR_CHECK(back.resyncs == 0 && back.world_resends == 0);
        count_avatars(&all, &returned);
        PURR_CHECK(all == 2 && returned == 1);
        purr_shard_client_destroy(player);
        pd.client.transport = purr_loopback_endpoint(net, 100u);
        pd.client.cookie = 0;
        player = purr_shard_client_create(&pd, now);
        update_for(2.0);
        PURR_CHECK(purr_client_status_of(purr_shard_client_home(player)).player.id != first.player.id);
        count_avatars(&all, &returned);
        PURR_CHECK(all == 3 && returned == 1);
        purr_shard_client_destroy(player);
        player = NULL;
        purr_shards_destroy(shards);
        purr_loopback_destroy(net);
    }
}

PURR_TEST(shards_lifecycle_messages_reject_invalid_player_slots_without_changing_the_world)
{
    now = 0;
    net = purr_loopback_create(17);
    shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60,
        .world = {{-40, -10, 0}, {40, 10, 0}}, .split = {1, 1, 1}, .transports = transports}, now);
    PURR_REQUIRE(shards);
    purr_world *root = (purr_world *)(uintptr_t)purr_shards_world(shards, 0);
    const uint64_t before = purr_game_api.hash_world(root);
    const uint32_t invalid[] = {0, 5, UINT32_MAX}; // The fixture takes four players.
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; i++) {
        uint8_t bytes[16]; purr_writer message = {bytes, sizeof bytes, 0, false, false};
        purr_shard_header(&message, PURR_SHARD_PLAYER, PURR_SHARD_ORCHESTRATOR, 0);
        purr_write_u8(&message, 1); purr_write_u32(&message, invalid[i]);
        PURR_CHECK(!purr_game_api.shards->receive(root, bytes, message.size));
        PURR_CHECK(purr_game_api.hash_world(root) == before);
    }
    purr_shards_destroy(shards); purr_loopback_destroy(net);
}

typedef struct interrupted_link { purr_transport wire; bool blocked; } interrupted_link;
static interrupted_link interrupted[8];
static void interrupted_send(void *self, purr_address to, const void *data, uint32_t size)
{
    interrupted_link *link = self;
    if (!link->blocked) link->wire.send(link->wire.self, to, data, size);
}
static uint32_t interrupted_receive(void *self, purr_address *from, void *data, uint32_t size)
{
    interrupted_link *link = self;
    uint32_t n;
    while ((n = link->wire.receive(link->wire.self, from, data, size))) if (!link->blocked) return n;
    return 0;
}
static void interrupted_close(void *self)
{
    interrupted_link *link = self;
    if (link->wire.close) link->wire.close(link->wire.self);
}
static bool interrupted_reach(void *user, uint32_t shard, uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)user; (void)match;
    if (shard >= 8) return false;
    interrupted[shard].wire = purr_loopback_endpoint(net, 100 + shard);
    *transport = (purr_transport){.self = &interrupted[shard], .send = interrupted_send,
        .receive = interrupted_receive, .close = interrupted_close};
    *server = purr_loopback_address(10 + shard);
    return true;
}

PURR_TEST(shards_a_timed_out_neighbour_recovers_before_the_player_crosses)
{
    now = walk_until = 0;
    memset(interrupted, 0, sizeof interrupted);
    net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05});
    shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60,
        .world = {{-40, -10, 0}, {40, 10, 0}}, .split = {2, 1, 1}, .transports = transports}, now);
    PURR_REQUIRE(shards);
    player = purr_shard_client_create(&(purr_shard_client_desc){
        .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100),
            .server = purr_loopback_address(10), .sample = sample, .lead = 2}, .reach = interrupted_reach}, now);
    PURR_REQUIRE(player);
    run(3);
    const purr_player_id id = purr_client_status_of(purr_shard_client_home(player)).player;
    purr_shard_client_watch(player, &(purr_shard_box){{20, -5, 0}, {35, 5, 0}});
    run(3);
    PURR_REQUIRE(purr_shard_client_session(player, 2));
    PURR_REQUIRE(purr_client_status_of(purr_shard_client_session(player, 2)).state == PURR_SESSION_CONNECTED);
    interrupted[2].blocked = true;
    run(7);
    interrupted[2].blocked = false;
    run(4);
    PURR_CHECK(purr_client_status_of(purr_shard_client_session(player, 2)).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(purr_shard_client_home(player)).state == PURR_SESSION_CONNECTED);
    walk_until = now + 4;
    run(6);
    PURR_CHECK(purr_shard_client_home_shard(player) == 2);
    const purr_client_status status = purr_client_status_of(purr_shard_client_home(player));
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.player.id == id.id);
    purr_entity e; Avatar a;
    PURR_CHECK(owners(&e, &a) == 1 && a.position.x > 16);
    purr_shard_client_destroy(player);
    purr_shards_destroy(shards);
    purr_loopback_destroy(net);
}

PURR_TEST(shards_repeated_crossings_and_a_four_region_corner_keep_one_visible_avatar)
{
    const unsigned rates[] = {60, 144, 240};
    const purr_net_conditions conditions[] = {
        {.latency = 0.02, .jitter = 0.005},
        {.latency = 0.05, .jitter = 0.02, .loss = 0.05},
        {.latency = 0.1, .jitter = 0.05, .loss = 0.15}};
    const struct { purr_float2 move; double seconds; } path[] = {
        {{0, 0}, 3}, {{0, -1}, 1.5}, {{1, 0}, 3}, {{0, 1}, 3},
        {{-1, 0}, 3}, {{0, -1}, 3}, {{1, 1}, 3}, {{-1, -1}, 3}, {{0, 0}, 3}};
    for (unsigned trial = 0; trial < 3; trial++) {
        now = 0;
        net = purr_loopback_create(51 + trial);
        purr_loopback_set_conditions(net, conditions[trial]);
        shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60,
            .world = {{-40, -40, 0}, {40, 40, 0}}, .split = {2, 2, 1}, .transports = transports}, now);
        PURR_REQUIRE(shards);
        purr_float2 move = {0};
        heard = (purr_event_log){.taken = true};
        player = purr_shard_client_create(&(purr_shard_client_desc){
            .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100),
                .server = purr_loopback_address(10), .sample = steer_sample, .user = &move, .lead = 2, .events = &heard},
            .reach = reach}, now);
        PURR_REQUIRE(player);
        purr_local_init(&local);
        memset(&devices, 0, sizeof devices);
        memset(&views, 0, sizeof views);
        unsigned last_server = 0, missing = 0, duplicate = 0, double_owner = 0;
        purr_entity identity = {0};
        for (unsigned leg = 0; leg < sizeof path / sizeof *path; leg++) {
            move = path[leg].move;
            const unsigned frames = (unsigned)(path[leg].seconds * rates[trial]);
            for (unsigned step = 0; step < frames; step++) {
                now += 1.0 / rates[trial];
                purr_loopback_set_time(net, now);
                const unsigned server_tick = (unsigned)(now * 60);
                if (server_tick != last_server) { purr_shards_update(shards, now); last_server = server_tick; }
                purr_shard_client_update(player, now);
                purr_entity e = {0}; Avatar a = {0};
                const int owned = owners(&e, &a);
                double_owner += owned > 1;
                if (owned == 1) {
                    if (purr_entity_is_null(identity)) identity = e;
                    PURR_CHECK(purr_entity_equal(e, identity));
                }
                const Sight sight = frame();
                if (now > 3) { missing += sight.avatars == 0; duplicate += sight.avatars > 1; }
            }
        }
        PURR_CHECK(missing == 0);
        PURR_CHECK(duplicate == 0);
        PURR_CHECK(double_owner == 0);
        PURR_CHECK(purr_shard_client_moves(player) >= 5);
        const purr_client_status status = purr_client_status_of(purr_shard_client_home(player));
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.verified_tick > 1400);
        purr_shard_client_destroy(player);
        purr_shards_destroy(shards);
        purr_loopback_destroy(net);
        purr_local_free(&local);
        purr_event_log_free(&heard);
    }
}

// Steps, each with a frame, and the most markers any frame drew; a frame
// that didn't draw the avatar once fails
static int watch_run(const double seconds)
{
    int most = 0;
    const double until = now + seconds;
    while (now < until) {
        run(1.0 / 120.0);
        const Sight sight = frame();
        if (sight.drawn > most) most = sight.drawn;
        if (sight.queried > most) most = sight.queried;
        PURR_CHECK(sight.avatars == 1 || now < 1.0); // Once it's spawned
    }
    return most;
}

PURR_TEST(shards_a_machine_watches_an_area_far_from_its_player)
{
    now = 0;
    walk_until = 0;
    net = purr_loopback_create(3);
    const purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                                .split = {2, 1, 1}, .transports = transports};
    shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    heard = (purr_event_log){.taken = true};
    const purr_shard_client_desc pd = {
        .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100u), .server = purr_loopback_address(10u),
                   .sample = sample, .lead = 2, .events = &heard},
        .reach = reach,
    };
    player = purr_shard_client_create(&pd, now);
    PURR_REQUIRE(player != NULL);
    purr_local_init(&local);

    // Its avatar on the left, it sees the copy the left region holds of the marker near the border
    PURR_CHECK(watch_run(2.0) <= 4);
    PURR_CHECK(purr_shard_client_home_shard(player) == 1);
    Sight sight = frame();
    PURR_CHECK(sight.drawn == 1 && sight.queried == 1 && sight.named == 0);
    PURR_CHECK(sight.x > 2.5f && sight.x < 3.5f);
    PURR_CHECK(purr_shard_client_session(player, 2) == NULL);
    PURR_CHECK(sight.blinks == 0); // The markers are the right's, and it hears none of the right's code
    PURR_CHECK(sight.shown == 1 && sight.hidden == 0); // The copy of the near one
    PURR_CHECK(sight.of == 2 && sight.rowsOf == 2); // ...which the right owns (Shards.Of), though the left's copy is drawn
    PURR_CHECK(sight.avatarOf == 1);

    // Watching the right: every marker once, the near one from the right's own world
    local.Sight.watching = true;
    PURR_CHECK(watch_run(2.0) <= 4);
    PURR_CHECK(purr_shard_client_session(player, 2) != NULL);
    PURR_CHECK(purr_shard_client_home_shard(player) == 1); // It plays where its avatar is, as before
    sight = frame();
    PURR_CHECK(sight.drawn == 4 && sight.queried == 4);
    PURR_CHECK(sight.named == 3); // The far ones' names, read from the right's world
    PURR_CHECK(sight.found == 3); // ...and through World, which finds them there
    PURR_CHECK(sight.called == 3); // ...and through a function's World, the same
    PURR_CHECK(sight.marked == 4); // ...and every marker's cell, a grid copied out of the world that has it
    PURR_CHECK(sight.x > 92.5f && sight.x < 93.5f);
    const purr_client_status right = purr_client_status_of(purr_shard_client_session(player, 2));
    PURR_CHECK(right.state == PURR_SESSION_CONNECTED && right.resyncs == 0 && right.world_resends == 0);
    PURR_CHECK(sight.blinks >= 8); // The right's markers' blinks, from the right's own ticks
    PURR_CHECK(sight.shown == 4 && sight.hidden == 0); // The far ones came to be seen; the near one already was
    PURR_CHECK(sight.of == 8 && sight.rowsOf == 8); // Every marker the right's

    // Watching no more: the right's shard goes, and the copy is what it sees again
    local.Sight.watching = false;
    PURR_CHECK(watch_run(1.0) <= 4);
    PURR_CHECK(purr_shard_client_session(player, 2) == NULL);
    sight = frame();
    PURR_CHECK(sight.drawn == 1 && sight.queried == 1);
    PURR_CHECK(sight.shown == 4 && sight.hidden == 3); // The far ones went; the near one's copy stayed

    // Walking across the border, its avatar is drawn once every frame: by the
    // shard that owns it, or while it's on its way, by the first with a copy.
    // It joins the right's shard once: while the avatar's on its way from one
    // to the other, which neither owns, its route keeps both.
    const uint32_t joins = purr_shard_client_joins(player);
    walk_until = now + 4.0;
    watch_run(5.0);
    PURR_CHECK(purr_shard_client_home_shard(player) == 2);
    PURR_CHECK(purr_shard_client_joins(player) == joins + 1u);
    sight = frame();
    PURR_CHECK(sight.shown == 7 && sight.hidden == 3); // The far ones again, each once, as the right came near
    PURR_CHECK(sight.avatarOf == 2);

    purr_local_free(&local);
    purr_event_log_free(&heard);
    purr_shard_client_destroy(player);
    purr_shards_destroy(shards);
    purr_loopback_destroy(net);
}

// A sharded world on a dedicated server (purr/hosting.h): each shard one of
// its matches, the root its front, which a request for match 0 joins. A
// session let in at the front follows its avatar to the shards it walks into,
// each a match it's let into over the front's own connection.
static uint64_t entropy_state;

static uint64_t entropy(void)
{
    entropy_state += 0x9E3779B97F4A7C15ull;
    return entropy_state;
}

static const purr_world *home_avatar(const purr_session *s, Avatar *found)
{
    const purr_world *w = purr_session_world(s);
    int owned = 0;
    for (uint32_t index = 0; w && index < w->entities.next_unused; index++) {
        if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
            index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
            continue;
        }
        const purr_entity e = purr_entity_in_slot(&w->entities, index);
        if (purr_entity_is_null(e) || !purr_has_Avatar(w, e) || purr_has_purr_ghost(w, e)) continue;
        *found = purr_get_Avatar(w, e);
        owned++;
    }
    return owned == 1 ? w : NULL;
}

PURR_TEST(shards_a_player_joins_a_dedicated_sharded_world)
{
    now = 0;
    walk_until = 0;
    net = purr_loopback_create(5);
    purr_hosting *host = purr_hosting_create(&(purr_hosting_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1u),
                                                                  .entropy = entropy, .allow_anonymous_join = true}, now);
    PURR_REQUIRE(host != NULL);
    shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                                                    .split = {2, 1, 1}, .host_start = purr_shards_hosting_start,
                                                    .host_stop = purr_shards_hosting_stop, .user = host}, now);
    PURR_REQUIRE(shards != NULL);
    PURR_CHECK(purr_hosting_match_count(host) == 3);
    purr_hosting_client_desc front = {.transport = purr_loopback_endpoint(net, 2u), .server = purr_loopback_address(1u),
                                      .match = 0, .nonce = 77};
    memcpy(front.simulation, purr_game_api.simulation, 32);
    purr_hosting_client *admission = purr_hosting_client_create(&front, now);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample});
    PURR_REQUIRE(admission != NULL && s != NULL);
    bool joined = false;
    for (int step = 0; step < 1200; step++) {
        now += 1.0 / 120.0;
        if (step == 240) walk_until = now + 4.0;
        purr_loopback_set_time(net, now);
        purr_hosting_update(host, now);
        purr_shards_update(shards, now);
        purr_hosting_client_update(admission, now);
        if (!joined && purr_hosting_client_result(admission) == PURR_HOSTING_ACCEPTED) {
            purr_session_join(s, purr_hosting_client_transport(admission), purr_hosting_client_address(admission), now);
            joined = true;
        }
        purr_session_update(s, now);
    }
    PURR_CHECK(joined);
    PURR_CHECK(purr_server_player_count(purr_shards_server(shards, 2)) == 1); // Playing in the right region's match
    Avatar a = {0};
    PURR_CHECK(home_avatar(s, &a) != NULL); // It plays in the shard that owns its avatar...
    PURR_CHECK(a.position.x > 18.0f && a.position.x < 21.0f); // ...across the border, its input there the whole way
    const purr_session_status status = purr_session_status_of(s);
    PURR_CHECK(status.client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status.client.resyncs == 0 && status.client.world_resends == 0);

    // Watching the left from the right: the left's match, as the map has it, let in beside the others
    PURR_CHECK(purr_server_player_count(purr_shards_server(shards, 1)) == 0);
    purr_session_watch(s, &(purr_shard_box){{-35, -5, 0}, {-25, 5, 0}});
    for (int step = 0; step < 240; step++) {
        now += 1.0 / 120.0;
        purr_loopback_set_time(net, now);
        purr_hosting_update(host, now);
        purr_shards_update(shards, now);
        purr_hosting_client_update(admission, now);
        purr_session_update(s, now);
    }
    PURR_CHECK(purr_server_player_count(purr_shards_server(shards, 1)) == 1);
    purr_view_worlds views[4];
    uint32_t ids[4];
    PURR_CHECK(purr_session_views(s, views, ids, 4) == 1);
    PURR_CHECK(ids[0] == 1 && views[0].current != NULL);
    PURR_CHECK(home_avatar(s, &a) != NULL); // Still at home where its avatar is
    purr_session_destroy(s);
    purr_hosting_client_destroy(admission);
    purr_shards_destroy(shards);
    purr_hosting_destroy(host);
    purr_loopback_destroy(net);
}

// The loopback as a network whose bytes count, in and out
static purr_transport wired;
static uint64_t wired_out, wired_in, wired_sends, wired_receives;

static void wired_send(void *self, purr_address to, const void *data, const uint32_t size)
{
    (void)self;
    to.kind = PURR_ADDRESS_LOOPBACK;
    wired_out += size;
    wired_sends++;
    wired.send(wired.self, to, data, size);
}

static uint32_t wired_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    (void)self;
    const uint32_t size = wired.receive(wired.self, from, data, capacity);
    from->kind = PURR_ADDRESS_IPV4;
    wired_in += size;
    wired_receives += size > 0;
    return size;
}

static void wired_close(void *self)
{
    (void)self;
    wired.close(wired.self);
}

// What a session says it sent and received is of every shard it follows, and of those it followed before
PURR_TEST(shards_a_players_traffic_counts_every_shard)
{
    now = 0;
    walk_until = 0;
    net = purr_loopback_create(5);
    wired = purr_loopback_endpoint(net, 2u);
    wired_out = wired_in = wired_sends = wired_receives = 0;
    purr_hosting *host = purr_hosting_create(&(purr_hosting_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1u),
                                                                  .entropy = entropy, .allow_anonymous_join = true}, now);
    PURR_REQUIRE(host != NULL);
    shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                                                    .split = {2, 1, 1}, .host_start = purr_shards_hosting_start,
                                                    .host_stop = purr_shards_hosting_stop, .user = host}, now);
    PURR_REQUIRE(shards != NULL);
    purr_address server = purr_loopback_address(1u);
    server.kind = PURR_ADDRESS_IPV4;
    purr_hosting_client_desc front = {.transport = {.send = wired_send, .receive = wired_receive, .close = wired_close}, .server = server, .nonce = 77};
    memcpy(front.simulation, purr_game_api.simulation, 32);
    purr_hosting_client *admission = purr_hosting_client_create(&front, now);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample});
    PURR_REQUIRE(admission != NULL && s != NULL);
    bool joined = false;
    uint64_t sent = 0, received = 0;
    for (int step = 0; step < 2400; step++) {
        now += 1.0 / 120.0;
        if (step == 480) walk_until = now + 4.0; // To the right, where it's at home from then on
        // Watching the left from there, and then no longer
        if (step == 1200) purr_session_watch(s, &(purr_shard_box){{-35, -5, 0}, {-25, 5, 0}});
        if (step == 1800) purr_session_watch(s, NULL);
        purr_loopback_set_time(net, now);
        purr_hosting_update(host, now);
        purr_shards_update(shards, now);
        purr_hosting_client_update(admission, now);
        if (!joined && purr_hosting_client_result(admission) == PURR_HOSTING_ACCEPTED) {
            purr_session_join(s, purr_hosting_client_transport(admission), purr_hosting_client_address(admission), now);
            joined = true;
        }
        purr_session_update(s, now);
        const purr_session_status status = purr_session_status_of(s);
        PURR_CHECK(status.sent_bytes >= sent && status.received_bytes >= received); // It only ever grows
        sent = status.sent_bytes;
        received = status.received_bytes;
        if (step == 1700) PURR_CHECK(purr_server_player_count(purr_shards_server(shards, 1)) == 1);
    }
    PURR_CHECK(joined);
    // Every byte but hosting's: 24 in front of each datagram, and the few datagrams that let it in
    const uint64_t out = wired_out - 24u * wired_sends, in = wired_in - 24u * wired_receives;
    PURR_CHECK(sent <= out && out - sent < 1000u);
    PURR_CHECK(received <= in && in - received < 1000u);
    purr_session_leave(s);
    PURR_CHECK(purr_session_status_of(s).received_bytes >= received); // ...and is kept after it
    purr_session_destroy(s);
    purr_hosting_client_destroy(admission);
    purr_shards_destroy(shards);
    purr_hosting_destroy(host);
    purr_loopback_destroy(net);
}

// What a recorder is told of a sharded match (purr_session_recorder): its home's world of each tick, and beside it each
// other shard's of that tick, or its latest before it, whichever machine stood still and for how long
typedef struct beside_told {
    uint32_t count, home_wrong, wrong, back; // Of the worlds beside: those of a later tick, and those older than the one before
    uint32_t last[8];
} beside_told;

static void beside_verified(void *user, const uint32_t tick, const void *world, const purr_event_log *heard)
{
    (void)heard;
    ((beside_told *)user)->home_wrong += (uint32_t)((const purr_world *)world)->Time.tick != tick;
}

static void beside_worlds(void *user, const uint32_t tick, const uint32_t count, const void *const *worlds, const uint32_t *ids)
{
    beside_told *told = user;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t its = (uint32_t)((const purr_world *)worlds[i])->Time.tick;
        told->count++;
        told->wrong += its > tick;
        if (ids[i] >= 8u) continue;
        told->back += its < told->last[ids[i]];
        told->last[ids[i]] = its;
    }
}

static uint32_t beside_next(uint32_t *s)
{
    return *s ^= *s << 13, *s ^= *s >> 17, *s ^= *s << 5;
}

PURR_TEST(shards_a_recorder_is_told_each_shards_own_tick)
{
    static const uint32_t matches[] = {1, 4, 33, 44, 60, 114, 176, 219}; // In all but the first, a tick is told after its world left a ring
    beside_told told = {0};
    for (uint32_t k = 0; k < sizeof matches / sizeof *matches; k++) {
        const uint32_t match = matches[k];
        uint32_t seed = match * 2654435761u + 1u;
        now = 0;
        walk_until = 1.6; // Up to the border, with both regions followed from there on
        memset(told.last, 0, sizeof told.last);
        net = purr_loopback_create(match);
        purr_hosting *host = purr_hosting_create(&(purr_hosting_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1u),
                                                                      .entropy = entropy, .allow_anonymous_join = true}, now);
        shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                                                        .split = {2, 1, 1}, .host_start = purr_shards_hosting_start,
                                                        .host_stop = purr_shards_hosting_stop, .user = host}, now);
        const purr_net_conditions conditions = {0.01 * (beside_next(&seed) % 12u), 0.01 * (beside_next(&seed) % 3u), 0.01 * (beside_next(&seed) % 6u)};
        purr_hosting_client_desc front = {.server = purr_loopback_address(1u), .match = 0, .nonce = 77};
        PURR_REQUIRE(host != NULL && shards != NULL);
        PURR_REQUIRE(purr_net_conditioned(purr_loopback_endpoint(net, 2u), conditions, match, NULL, NULL, &front.transport));
        memcpy(front.simulation, purr_game_api.simulation, 32);
        purr_hosting_client *admission = purr_hosting_client_create(&front, now);
        purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample});
        PURR_REQUIRE(admission != NULL && s != NULL);
        purr_session_record(s, &(purr_session_recorder){.user = &told, .verified = beside_verified, .beside = beside_worlds});
        bool joined = false;
        double still[2] = {0, 0}, next_stall = 3.0;
        while (now < 20.0) {
            now += 1.0 / 120.0;
            purr_loopback_set_time(net, now);
            if (now > next_stall) { // The server or the player's machine stands still for up to 1.8 seconds
                still[beside_next(&seed) & 1u] = now + 0.02 + 0.001 * (beside_next(&seed) % 1800u);
                next_stall = now + 0.001 * (beside_next(&seed) % 2500u);
            }
            if (now >= still[0]) {
                purr_hosting_update(host, now);
                purr_shards_update(shards, now);
            }
            if (now < still[1]) continue;
            purr_hosting_client_update(admission, now);
            if (!joined && purr_hosting_client_result(admission) == PURR_HOSTING_ACCEPTED) {
                purr_session_join(s, purr_hosting_client_transport(admission), purr_hosting_client_address(admission), now);
                joined = true;
            }
            purr_session_update(s, now);
        }
        purr_session_destroy(s);
        purr_hosting_client_destroy(admission);
        purr_shards_destroy(shards);
        purr_hosting_destroy(host);
        purr_loopback_destroy(net);
    }
    PURR_CHECK(told.count > 3000);
    PURR_CHECK(told.home_wrong == 0);
    PURR_CHECK(told.wrong == 0);
    PURR_CHECK(told.back == 0);
}

// Packets (purr_session_send_packet) reach every player, whichever server each is at home on: one walks away across
// the border while they talk, and nothing of it comes twice.
typedef struct talker {
    purr_session *session;
    purr_hosting_client *admission;
    bool joined;
    uint32_t sent;
    uint32_t heard[1024]; // How many times each number of the other's came
    uint32_t last;
    uint32_t strangers; // Packets that weren't the other's, or not as they were sent
} talker;

static void talk_sample(void *user, const uint32_t tick, void *input)
{
    if (user) sample(NULL, tick, input);
    else *(Controls *)input = (Controls){0};
}

static void talk_heard(void *user, const purr_player_id sender, const uint32_t type, const uint8_t *data, const uint32_t size)
{
    talker *t = user;
    uint32_t number = 0;
    if (size == sizeof number) memcpy(&number, data, sizeof number);
    const purr_player_id mine = purr_session_status_of(t->session).client.player;
    if (type != 7u || size != sizeof number || number >= 1024u || !sender.id || sender.id == mine.id) {
        t->strangers++;
        return;
    }
    t->heard[number]++;
    t->last = number;
}

PURR_TEST(shards_packets_reach_players_at_home_on_other_servers)
{
    now = 0;
    walk_until = 0;
    net = purr_loopback_create(5);
    purr_hosting *host = purr_hosting_create(&(purr_hosting_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 1u),
                                                                  .entropy = entropy, .allow_anonymous_join = true}, now);
    PURR_REQUIRE(host != NULL);
    shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                                                    .split = {2, 1, 1}, .host_start = purr_shards_hosting_start,
                                                    .host_stop = purr_shards_hosting_stop, .user = host}, now);
    PURR_REQUIRE(shards != NULL);
    static talker both[2];
    memset(both, 0, sizeof both);
    for (uint32_t i = 0; i < 2u; i++) {
        purr_hosting_client_desc front = {.transport = purr_loopback_endpoint(net, 2u + i), .server = purr_loopback_address(1u),
                                          .match = 0, .nonce = 77u + i};
        memcpy(front.simulation, purr_game_api.simulation, 32);
        both[i].admission = purr_hosting_client_create(&front, now);
        both[i].session = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = talk_sample,
                                                                   .user = i ? (void *)both : NULL});
        PURR_REQUIRE(both[i].admission != NULL && both[i].session != NULL);
        const uint32_t type = 7u;
        PURR_CHECK(purr_session_hear_packets(both[i].session, &type, 1u, talk_heard, &both[i]));
    }
    uint32_t quiet = 0; // The first number sent once both were in, then the first after the walk
    uint32_t walked = 0;
    for (int step = 0; step < 1800; step++) {
        now += 1.0 / 120.0;
        if (step == 480) walk_until = now + 4.0;
        purr_loopback_set_time(net, now);
        purr_hosting_update(host, now);
        purr_shards_update(shards, now);
        for (uint32_t i = 0; i < 2u; i++) {
            talker *t = &both[i];
            purr_hosting_client_update(t->admission, now);
            if (!t->joined && purr_hosting_client_result(t->admission) == PURR_HOSTING_ACCEPTED) {
                purr_session_join(t->session, purr_hosting_client_transport(t->admission), purr_hosting_client_address(t->admission), now);
                t->joined = true;
            }
            purr_session_update(t->session, now);
        }
        if (step == 360) quiet = both[0].sent + 1u;
        if (step == 1200) walked = both[0].sent + 1u;
        if (step < 300 || step % 4 || step > 1780) continue;
        // The one who stays to the other by name, the one who walks to everyone
        const purr_player_id other = purr_session_status_of(both[1].session).client.player;
        for (uint32_t i = 0; i < 2u; i++) {
            const uint32_t number = ++both[i].sent;
            PURR_CHECK(purr_session_send_packet(both[i].session, 7u, i ? NULL : &other, i ? 0u : 1u, (const uint8_t *)&number,
                                                sizeof number) == PURR_PACKET_SENT);
        }
    }
    PURR_CHECK(purr_server_player_count(purr_shards_server(shards, 1)) == 1); // Each on a server the other isn't on
    PURR_CHECK(purr_server_player_count(purr_shards_server(shards, 2)) == 1);
    PURR_REQUIRE(quiet > 1u && walked > quiet && both[0].sent > walked);
    for (uint32_t i = 0; i < 2u; i++) {
        uint32_t lost = 0;
        for (uint32_t number = 1; number <= both[1u - i].sent; number++) {
            PURR_CHECK(both[i].heard[number] <= 1u);
            if (number >= quiet && !both[i].heard[number]) lost++;
            if (number >= walked) PURR_CHECK(both[i].heard[number] == 1u); // Apart, and all of it comes
        }
        PURR_CHECK(lost <= 8u); // A few, as a home moves
        PURR_CHECK(both[i].strangers == 0u);
        purr_session_destroy(both[i].session);
        purr_hosting_client_destroy(both[i].admission);
    }
    purr_shards_destroy(shards);
    purr_hosting_destroy(host);
    purr_loopback_destroy(net);
}

// The standard host's way: a session that starts a sharded game's match runs
// every shard on this machine, its player at home wherever its avatar is
PURR_TEST(shards_a_session_plays_a_sharded_match_on_this_machine)
{
    now = 0;
    walk_until = 0;
    purr_session *s = purr_session_create(&(purr_session_desc){
        .game = &purr_game_api, .tick_rate = 60, .sample = sample,
        .shard_world = {{-40, -10, 0}, {40, 10, 0}}, .shard_split = {2, 1, 1}});
    PURR_REQUIRE(s != NULL);
    purr_session_start(s, NULL, now);
    const purr_world *w = NULL;
    for (int i = 0; i < 240; i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    PURR_CHECK(purr_session_status_of(s).client.state == PURR_SESSION_CONNECTED);
    walk_until = now + 4.0;
    for (int i = 0; i < 720; i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    // The world it plays in is the one that owns its avatar, at the walk's end
    w = purr_session_world(s);
    PURR_REQUIRE(w != NULL);
    int owned = 0;
    for (uint32_t index = 0; index < w->entities.next_unused; index++) {
        if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
            index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
            continue;
        }
        const purr_entity e = purr_entity_in_slot(&w->entities, index);
        if (purr_entity_is_null(e) || !purr_has_Avatar(w, e) || purr_has_purr_ghost(w, e)) continue;
        owned++;
        PURR_CHECK(purr_get_Avatar(w, e).position.x > 18.0f);
    }
    PURR_CHECK(owned == 1);
    PURR_CHECK(purr_session_status_of(s).client.resyncs == 0 && purr_session_status_of(s).client.world_resends == 0);
    purr_session_destroy(s);
}

// Hot reloading a sharded match on this machine: every shard and every shard
// its player follows changes build at once, at a moment nothing the old build
// wrote is on its way between them (purr_session_can_reload). Each build here
// is a copy of the game's table; the one swapped out is zeroed, so anything
// still using it would fail. The second has another layout, carried over by
// copying each world, and the walk goes on across the border as it would have.
static int migrations;

static bool copy_over(void *user, const void *from, void *to)
{
    (void)user;
    migrations++;
    purr_world_copy(to, from);
    return true;
}

static void update_until_reloadable(purr_session *s)
{
    for (int i = 0; i < 600 && !purr_session_can_reload(s); i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    PURR_REQUIRE(purr_session_can_reload(s));
}

static purr_game builds[3];

PURR_TEST(shards_a_sharded_match_reloads_every_shard_at_once)
{
    now = 0;
    walk_until = 0;
    for (int i = 0; i < 3; i++) builds[i] = purr_game_api;
    builds[2].hash ^= 1u; // Another layout
    purr_session *s = purr_session_create(&(purr_session_desc){
        .game = &builds[0], .tick_rate = 60, .sample = sample,
        .shard_world = {{-40, -10, 0}, {40, 10, 0}}, .shard_split = {2, 1, 1}});
    PURR_REQUIRE(s != NULL);
    purr_session_start(s, NULL, now);
    for (int i = 0; i < 240; i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    PURR_REQUIRE(purr_session_status_of(s).client.state == PURR_SESSION_CONNECTED);
    walk_until = now + 4.0;
    for (int i = 0; i < 120; i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    // New code, the same layout
    update_until_reloadable(s);
    purr_session_set_game(s, &builds[1]);
    memset(&builds[0], 0, sizeof builds[0]);
    for (int i = 0; i < 120; i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    // Another layout, as the walk crosses the border
    update_until_reloadable(s);
    migrations = 0;
    PURR_REQUIRE(purr_session_migrate(s, &builds[2], copy_over, NULL));
    PURR_CHECK(migrations == 3); // The root's world and both regions'
    memset(&builds[1], 0, sizeof builds[1]);
    for (int i = 0; i < 720; i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    const purr_world *w = purr_session_world(s);
    PURR_REQUIRE(w != NULL);
    int owned = 0;
    for (uint32_t index = 0; index < w->entities.next_unused; index++) {
        if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
            index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
            continue;
        }
        const purr_entity e = purr_entity_in_slot(&w->entities, index);
        if (purr_entity_is_null(e) || !purr_has_Avatar(w, e) || purr_has_purr_ghost(w, e)) continue;
        owned++;
        PURR_CHECK(purr_get_Avatar(w, e).position.x > 18.0f); // It walked all the way, through both reloads
    }
    PURR_CHECK(owned == 1);
    const purr_session_status status = purr_session_status_of(s);
    PURR_CHECK(status.client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status.client.resyncs == 0 && status.client.world_resends == 0); // Each world it follows took its server's, carried over
    purr_session_destroy(s);
}

// A web build's hot reload: the old program hands the next its sharded match
// whole (purr_session_save_shards), every shard's world carried over in the
// checkpoint (purr_shard_checkpoint_rewrite, here by copying), and the new
// one goes on from it with this machine's player back as themselves: one
// avatar, walking on across the border.
static uint8_t *copy_world(void *user, const uint32_t shard, const uint8_t *world, const uint32_t size, uint32_t *out_size)
{
    (void)shard;
    (*(int *)user)++;
    uint8_t *copy = malloc(size ? size : 1u);
    if (copy) memcpy(copy, world, size);
    *out_size = size;
    return copy;
}

static int avatars(const purr_world *w, Avatar *found)
{
    int count = 0;
    for (uint32_t index = 0; w && index < w->entities.next_unused; index++) {
        if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
            index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
            continue;
        }
        const purr_entity e = purr_entity_in_slot(&w->entities, index);
        if (purr_entity_is_null(e) || !purr_has_Avatar(w, e) || purr_has_purr_ghost(w, e)) continue;
        *found = purr_get_Avatar(w, e);
        count++;
    }
    return count;
}

PURR_TEST(shards_a_sharded_match_goes_on_in_another_program)
{
    now = 0;
    walk_until = 0;
    const purr_session_desc desc = {.game = &purr_game_api, .tick_rate = 60, .sample = sample,
                                    .shard_world = {{-40, -10, 0}, {40, 10, 0}}, .shard_split = {2, 1, 1}};
    purr_session *s = purr_session_create(&desc);
    PURR_REQUIRE(s != NULL);
    purr_session_start(s, NULL, now);
    for (int i = 0; i < 240; i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    walk_until = now + 4.0;
    for (int i = 0; i < 120; i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    update_until_reloadable(s);
    uint32_t size = 0;
    uint64_t cookie = 0;
    uint8_t *saved = purr_session_save_shards(s, &size, &cookie);
    PURR_REQUIRE(saved != NULL && cookie != 0);
    const purr_player_id player = purr_session_status_of(s).client.player;
    purr_session_destroy(s);

    int worlds = 0;
    uint32_t carried_size = 0;
    uint8_t *carried = purr_shard_checkpoint_rewrite(saved, size, copy_world, &worlds, NULL, 0, &carried_size);
    free(saved);
    PURR_REQUIRE(carried != NULL);
    PURR_CHECK(worlds == 3);
    s = purr_session_create(&desc);
    PURR_REQUIRE(s != NULL);
    purr_session_start_shards_from(s, carried, carried_size, cookie, now);
    free(carried);
    for (int i = 0; i < 600; i++) {
        now += 1.0 / 120.0;
        purr_session_update(s, now);
    }
    const purr_session_status status = purr_session_status_of(s);
    PURR_CHECK(status.client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status.client.player.id == player.id); // The same player, joined no second time
    Avatar a = {0};
    int every = 0; // Across every shard: PlayerJoined spawned no second avatar
    for (uint32_t i = 0; i < purr_shards_count(purr_session_shards(s)); i++) {
        Avatar b;
        every += avatars(purr_shards_world(purr_session_shards(s), i), &b);
    }
    PURR_CHECK(every == 1);
    PURR_CHECK(avatars(purr_session_world(s), &a) == 1);
    PURR_CHECK(a.position.x > 18.0f);
    purr_session_destroy(s);
}
