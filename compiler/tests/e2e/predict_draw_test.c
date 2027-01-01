#include <stdlib.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"
#include "purr/layout.h"
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;
static purr_world p, q, prev;
static purr_local local;
static purr_views views;
static purr_packet packet;

static void start(void)
{
    purr_local_init(&local);
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, purr_player_from_index(0), NULL);
    p.inputs[0].step = 3;
    p.inputs[1].step = 4;
    purr_world_tick(&p);
    q.inputs[0].step = 8;
    q.inputs[1].step = 9;
    q.inputs[1].purrCamera.lens.fieldOfView = 6500;
    purr_world_tick(&q);
    purr_world_copy(&prev, &q);
    q.Score.level = 21;
    q.Score.ticks = 17;
    p.Active.level = 10;
    packet.far_world = &q;
    packet.far_previous = &prev;
    packet.far_alpha = 0.25f;
}

static void finish(void)
{
    purr_packet_free(&packet);
    purr_local_free(&local);
    purr_world_free(&prev);
    purr_world_free(&p);
    purr_world_free(&q);
}

PURR_TEST(draw_reads)
{
    start();
#ifdef DRAW_shards
    const purr_world empty = {0};
    purr_frame_shards(&(purr_view_worlds){.current = &empty}, 1);
#endif
    purr_frame(&p, NULL, 1, &q, &prev, 0.25f, &local, &views);
#ifdef DRAW_shards
    PURR_CHECK(purr_shard_world_now() == &p);
#endif
    PURR_CHECK(local.Drawn.mine == 3);
    PURR_CHECK(local.Drawn.other == 9);
    PURR_CHECK(local.Drawn.asked == 9);
    PURR_CHECK(local.Drawn.linked == 9);
    PURR_CHECK(local.Drawn.lens == 65);
    PURR_CHECK(local.Drawn.active == 10);
    PURR_CHECK(local.Drawn.level == 6 && local.Drawn.ticks == 17);
    finish();
}

// A refresh changes the stale copy of Score. It never moved on screen.
PURR_TEST(draw_confirmed_correction)
{
    start();
    prev.Score.center.x = 2;
    p.Score.center.x = 12;
    q.Score.center.x = 32;
    purr_local_correct(&local, &(purr_view_correction){.before = &prev, .after = &p, .alpha = 1,
        .verified = &q, .verified_alpha = 1});
    purr_frame(&p, NULL, 1, &q, NULL, 1, &local, &views);
    PURR_CHECK(local.Drawn.center == 32);
    finish();
}

PURR_TEST(draw_packet)
{
    start();
    purr_game_embed.view(&p, NULL, 1, &local, 0, &packet);
#ifdef DRAW_shards
    PURR_CHECK(purr_shard_world_now() == &p);
#endif
    uint32_t at = 0;
    purr_packet_part part;
    Score score = {0};
    while (purr_packet_next(packet.bytes, packet.size, &at, &part)) {
        if (part.kind == PURR_PACKET_SINGLETON && !strcmp(purr_game_layout.types[part.type].name, "Score"))
            memcpy(&score, part.values, sizeof score);
    }
    PURR_CHECK(score.level == 6 && score.ticks == 17);
    finish();
}

// Only the tag changed in the two predictions. The confirmed picture is
// a quarter of the way from 100 to 140, ten units from the predicted one.
PURR_TEST(draw_crossing)
{
    start();
    purr_world near = {0};
    purr_world_copy(&near, &p);
    purr_game_api.predict_far(&near, purr_player_from_index(1), NULL);
    const purr_entity e = purr_entity_in_slot(&q.entities, 1);
    Body body = purr_get_Body(&q, e);
    PURR_REQUIRE(body.position.x == 100);
    body.position.x = 140;
    purr_set_Body(&q, e, body);
    for (int leaves = 0; leaves < 2; leaves++) {
        purr_local_correct(&local, NULL);
        const purr_view_correction c = {.before = leaves ? &near : &p, .after = leaves ? &p : &near, .alpha = 1,
            .verified = &q, .verified_previous = &prev, .verified_alpha = 0.25f};
        purr_local_correct(&local, &c);
        purr_frame(c.after, NULL, 1, &q, &prev, 0.25f, &local, &views);
        PURR_CHECK(local.Drawn.x == (leaves ? 100 : 110));
        purr_local_age_views(&local, 0.075f, 0.075f);
        purr_frame(c.after, NULL, 1, &q, &prev, 0.25f, &local, &views);
        PURR_CHECK(local.Drawn.x == 105);
        purr_game_embed.view(c.after, NULL, 1, &local, 0, &packet);
        uint32_t at = 0;
        purr_packet_part part;
        float x = 0;
        while (purr_packet_next(packet.bytes, packet.size, &at, &part)) {
            if (part.kind != PURR_PACKET_COMPONENT || strcmp(purr_game_layout.types[part.type].name, "Body")) continue;
            for (uint32_t i = 0; i < part.count; i++) {
                if (!purr_entity_equal(e, purr_packet_entity(packet.bytes, packet.size, part.rows[i], NULL))) continue;
                memcpy(&body, part.values + (size_t)i * part.stride, sizeof body);
                x = body.position.x;
            }
        }
        PURR_CHECK(x == 105);
    }
    purr_world_free(&near);
    finish();
}

static void change(purr_world *w, int action, purr_entity target)
{
    local.Orders.target = target;
    local.Orders.action = action;
    purr_frame(w, NULL, 1, NULL, NULL, 1, &local, &views);
    uint32_t size = 0;
    const uint8_t *bytes = purr_local_command(&local, 0, &size);
    PURR_REQUIRE(bytes && size);
    const purr_player_id who = purr_player_from_index(action == 4 || action == 8 ? 0 : 1);
    const uint32_t seq = purr_game_api.command_sequence(w, who, 0) + 1;
    PURR_REQUIRE(purr_game_api.command(w, who, 0, seq, bytes, size));
    purr_local_command_sent(&local, 0);
}

static bool same(void)
{
    purr_player_set near = {0};
    purr_players_add(&near, 0);
    return purr_game_api.near_same(&p, &q, &near, purr_player_from_index(0));
}

static int drawn_count(void)
{
    purr_frame(&p, NULL, 1, &q, NULL, 1, &local, &views);
    packet.far_world = &q;
    packet.far_alpha = 1;
    purr_game_embed.view(&p, NULL, 1, &local, 0, &packet);
    uint32_t at = 0;
    purr_packet_part part;
    while (purr_packet_next(packet.bytes, packet.size, &at, &part))
        if (part.kind == PURR_PACKET_COMPONENT && !strcmp(purr_game_layout.types[part.type].name, "Body"))
            return (int)part.count;
    return 0;
}

PURR_TEST(draw_cache)
{
    start();
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    const purr_entity other = purr_entity_in_slot(&q.entities, 1);
    change(&q, 3, other);
    purr_world_tick(&q);
    PURR_REQUIRE(drawn_count() == 3 && local.Drawn.count == 3);
    const void *cache = local.purr_draw[0];
    PURR_REQUIRE(cache);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_local_pack(&local, bytes, size) == size);
    PURR_CHECK(!((const purr_local *)(const void *)bytes)->purr_draw[0]);
    free(bytes);
    // Same worlds, same keys, different contents and prediction membership.
    const purr_entity e = purr_entity_in_slot(&q.entities, 3);
    purr_set_Body(&q, e, (Body){.position = {2, 0}});
    purr_set_Owner(&q, e, (Owner){.player = purr_player_from_index(0)});
    PURR_CHECK(drawn_count() == 2 && local.Drawn.count == 2);
    PURR_CHECK(local.purr_draw[0] == cache);
    finish();
    PURR_CHECK(!local.purr_draw[0]);
}

PURR_TEST(draw_far_commands)
{
    for (int action = 1; action <= 5; action++) {
        purr_local_init(&local);
        const purr_player_id me = purr_player_from_index(0);
        purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
        purr_world_init(&q, 1.0f / 60.0f);
        purr_world_copy(&p, &q);
        purr_game_api.predict_far(&p, me, NULL);
        const purr_entity other = purr_entity_in_slot(&q.entities, 1);
        const purr_entity mine = purr_entity_in_slot(&q.entities, 2);
        change(&q, action, other);
        purr_world_tick(&q);
        purr_world_tick(&p);
        PURR_CHECK(same() == (action != 4));
        if (action == 5) {
            PURR_CHECK(drawn_count() == 2);
            PURR_CHECK(local.Drawn.shown == 80 && local.Drawn.mark == 80);
        }
        if (action == 2 || action == 3) {
            const int count = action == 2 ? 1 : 3;
            if (action == 3) {
                Body body = purr_get_Body(&p, mine);
                body.target = purr_entity_in_slot(&q.entities, 3);
                purr_set_Body(&p, mine, body);
                purr_set_Body(&q, mine, body);
            }
            PURR_CHECK(drawn_count() == count);
            PURR_CHECK(local.Drawn.count == count);
            PURR_CHECK(local.Drawn.linked == (action == 2 ? 0 : 70));
        }
        p.purr_identity_clock++;
        PURR_CHECK(!same());
        finish();
    }
}

PURR_TEST(draw_clashing_birth)
{
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_copy(&p, &q);
    const purr_entity other = purr_entity_in_slot(&q.entities, 1);
    change(&q, 3, other);
    change(&p, 3, other);
    purr_world_tick(&q);
    purr_world_tick(&p);
    const purr_entity key = purr_entity_in_slot(&p.entities, 3);
    PURR_REQUIRE(!purr_entity_is_null(key) && purr_entity_equal(purr_entity_in_slot(&q.entities, 3), key));
    purr_game_api.predict_far(&p, purr_player_from_index(0), NULL);
    PURR_CHECK(same());
    purr_world_copy(&prev, &q);
    purr_set_Owner(&q, key, (Owner){.player = purr_player_from_index(0)});
    purr_set_Body(&q, key, (Body){.position = {2, 0}});
    PURR_CHECK(!same());
    purr_world_copy(&q, &prev);
    purr_set_Owner(&p, key, (Owner){.player = purr_player_from_index(0)});
    purr_set_Body(&p, key, (Body){.position = {2, 0}});
    purr_game_api.predict_far(&p, purr_player_from_index(0), NULL);
    PURR_CHECK(!same());
    finish();
}

// The same near spawn takes the confirmed world's hole and a fresh slot in
// the prediction. Reusing the slot must neither hide it nor change its key.
PURR_TEST(draw_hole)
{
    purr_local_init(&local);
    const purr_player_id me = purr_player_from_index(0);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_copy(&p, &q);
    const purr_entity mine = purr_entity_in_slot(&q.entities, 2);
    purr_game_api.predict_far(&p, me, NULL);
    change(&q, 2, purr_entity_in_slot(&q.entities, 1));
    purr_world_tick(&q);
    purr_world_tick(&p);
    change(&q, 4, mine);
    change(&p, 4, mine);
    purr_world_tick(&q);
    purr_world_tick(&p);
    const purr_entity key = purr_entity_in_slot(&p.entities, 3);
    PURR_REQUIRE(!purr_entity_is_null(key) && purr_entity_equal(key, purr_entity_in_slot(&q.entities, 1)));
    PURR_CHECK(same());
    p.entities.unkeyed_next++;
    PURR_CHECK(!same());
    p.entities.unkeyed_next--;
    const uint64_t before = purr_world_hash(&p), after = purr_world_hash(&q);
    PURR_CHECK(drawn_count() == 2 && local.Drawn.count == 2);
    PURR_CHECK(purr_world_hash(&p) == before && purr_world_hash(&q) == after);
    purr_set_Body(&q, key, (Body){.ticks = 11});
    PURR_CHECK(!same());
    finish();
}

PURR_TEST(draw_shown)
{
    purr_local_init(&local);
    const purr_player_id me = purr_player_from_index(0);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    purr_world_init(&q, 1.0f / 60.0f);
    const purr_entity other = purr_entity_in_slot(&q.entities, 1);
    change(&q, 5, other);
    purr_world_tick(&q);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, me, NULL);
    q.Score.ticks = 321;
    purr_set_Badge(&q, other, (Badge){.number = 90});
    purr_local_free(&local);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    PURR_CHECK(drawn_count() == 2);
    PURR_CHECK(local.Drawn.mark == 90 && local.Drawn.shown == 90);
    PURR_CHECK(local.Drawn.shownScore == 321);
    finish();
}

#ifdef DRAW_spawn
PURR_TEST(draw_unowned_spawn)
{
    purr_local_init(&local);
    const purr_player_id me = purr_player_from_index(0);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_copy(&p, &q);
    purr_player_set near = {0};
    purr_game_api.predict_far(&p, me, &near);
    const purr_entity mine = purr_entity_in_slot(&p.entities, 2);
    change(&p, 8, mine);
    purr_event_log events = {0};
    purr_world_tick_events(&p, NULL, &events);
    purr_game_api.predict_born(&p, NULL, me, &near);
    purr_local_events(&local, &events);
    PURR_CHECK(drawn_count() == 2 && local.Drawn.count == 2);
    PURR_CHECK(local.Drawn.born == 1);
    change(&q, 8, mine);
    purr_world_tick(&q);
    PURR_CHECK(drawn_count() == 3 && local.Drawn.count == 3);
    PURR_CHECK(local.Drawn.born == 1);
    purr_event_log_free(&events);
    finish();
}

#endif

#ifdef DRAW_owned
PURR_TEST(draw_hidden)
{
    purr_local_init(&local);
    const purr_player_id me = purr_player_from_index(0);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    purr_world_init(&prev, 1.0f / 60.0f);
    change(&prev, 6, purr_entity_in_slot(&prev.entities, 1));
    purr_world_tick(&prev);
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(&prev, me, &size);
    PURR_REQUIRE(bytes && purr_game_api.load_client_state(&q, bytes, size));
    free(bytes);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, me, NULL);
    PURR_CHECK(drawn_count() == 2 && local.Drawn.count == 2);
    PURR_CHECK(same());
    p.purr_visibility_state.next++;
    PURR_CHECK(!same());
    finish();
}
#endif

#ifdef DRAW_shards
PURR_TEST(draw_shard_guards)
{
    purr_local_init(&local);
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_tick(&q);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, purr_player_from_index(0), NULL);
    PURR_REQUIRE(same());
    // The shard runtime reads this even when no system takes it as a parameter.
    q.purr_shard_state.into++;
    PURR_CHECK(!same());
    finish();
}

PURR_TEST(draw_away)
{
    purr_local_init(&local);
    const purr_player_id me = purr_player_from_index(0);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    purr_world_init(&q, 1.0f / 60.0f);
    const purr_entity away = {1, 900};
    PURR_REQUIRE(purr_entity_install(&q.entities, away));
    purr_entity_forget(&q.entities, away, true);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, me, NULL);
    change(&q, 3, purr_entity_in_slot(&q.entities, 1));
    purr_world_tick(&q);
    purr_world_tick(&p);
    PURR_CHECK(same());
    PURR_CHECK(drawn_count() == 3 && local.Drawn.count == 3);
    PURR_REQUIRE(purr_entity_release(&q.entities, away));
    PURR_CHECK(!same());
    finish();
}
#endif

PURR_TEST(draw_command_brings_near)
{
    purr_local_init(&local);
    const purr_player_id me = purr_player_from_index(0);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_tick(&q);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, me, NULL);
    change(&q, 7, purr_entity_in_slot(&q.entities, 1));
    purr_world_tick(&q);
    purr_world_tick(&p);
    PURR_CHECK(!same());
    finish();
}

#if defined(DRAW_range) || defined(DRAW_shards)
PURR_TEST(draw_command_past_edge)
{
    purr_local_init(&local);
    const purr_player_id me = purr_player_from_index(0);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    purr_world_init(&q, 1.0f / 60.0f);
    const purr_entity other = purr_entity_in_slot(&q.entities, 1), mine = purr_entity_in_slot(&q.entities, 2);
    change(&q, 3, other);
    purr_world_tick(&q);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, me, NULL);
    // We passed a stationary far row while predictions stood. An unrelated
    // command did nothing to that row or anything in the predicted set.
    purr_set_Body(&q, mine, (Body){.position = {150, 0}});
    purr_set_Body(&p, mine, (Body){.position = {150, 0}});
    change(&q, 1, other);
    purr_world_tick(&p);
    purr_world_tick(&q);
    PURR_CHECK(same());
    purr_set_Body(&q, purr_entity_in_slot(&q.entities, 3), (Body){.position = {149, 0}});
    PURR_CHECK(!same());
    finish();
}
#endif

PURR_TEST(draw_owner)
{
    start();
    const purr_player_id me = purr_player_from_index(0);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    const purr_entity other = purr_entity_in_slot(&q.entities, 1);
    purr_set_Owner(&q, other, (Owner){.player = me});
    purr_frame(&p, NULL, 1, &q, &prev, 0.25f, &local, &views);
    PURR_CHECK(local.Drawn.claimed == 9);
    purr_game_api.hash_world(&p); // As a session does with each confirmed tick: a packet keeps parts by its pages' hashes
    purr_game_api.hash_world(&q);
    purr_game_embed.view(&p, NULL, 1, &local, 0, &packet);
    uint32_t flags = 0;
    bool found = false;
    for (uint32_t i = 0; i < purr_entity_slots_used(&q.entities); i++) {
        if (purr_entity_equal(other, purr_packet_entity(packet.bytes, packet.size, i, &flags))) {
            found = true;
            break;
        }
    }
    PURR_CHECK(found && (flags & 3u) == 3u);
    // Given away in a confirmed tick, and nothing else changed: the next packet can't keep the last one's entities
    purr_set_Owner(&q, other, (Owner){.player = purr_player_from_index(1)});
    purr_game_api.hash_world(&q);
    purr_game_embed.view(&p, NULL, 1, &local, 0, &packet);
    found = false;
    for (uint32_t i = 0; !found && i < purr_entity_slots_used(&q.entities); i++)
        found = purr_entity_equal(other, purr_packet_entity(packet.bytes, packet.size, i, &flags));
    PURR_CHECK(found && (flags & 3u) == 2u);
    finish();
}
