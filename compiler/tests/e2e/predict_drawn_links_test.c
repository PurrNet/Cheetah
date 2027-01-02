// What a client that predicts a part of its match alone shows each thing under: what it predicts as the predicted world has
// it, and the rest as the confirmed one it's shown from has it, whichever of the two its parent is. In random worlds, as
// views see it, by both ways to ask (up, and down through the children), and as an engine is told it.

#include <math.h>
#include <string.h>

#include "game.h"
#include "purr/drawn_links.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"
#include "purr/layout.h"
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

enum { THINGS = 96, PREDICTED = 0, CONFIRMED = 1, NOWHERE = 2 };

static purr_world start, predicted, confirmed, tags, ahead;
static purr_local local;
static purr_views views;
static purr_packet packet;
static purr_entity thing[THINGS]; // By its id, in either world
static int side[THINGS]; // Where a frame has each from
static uint64_t seed;

static uint32_t any(const uint32_t of)
{
    seed = seed * UINT64_C(6364136223846793005) + 1442695040888963407u;
    return (uint32_t)(seed >> 33) % of;
}

static purr_links links_of(const purr_world *w, const purr_entity e)
{
    static const purr_map_kind kind = {.entry_size = sizeof(purr_links_entry), .key_offset = offsetof(purr_links_entry, child)};
    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;
    for (int32_t i = 0; i < purr_map_entries(w->purr_hierarchy.nodes); i++) {
        const purr_links_entry *entry = purr_map_entry(w->purr_hierarchy.nodes, i, &kind);
        if (purr_map_live(entry) && purr_entity_equal(entry->child, e)) return entry->links;
    }
    return (purr_links){0};
}

static int apart, rings, orphans, mixed, far_below, near_below; // That the worlds were such as to tell something
static purr_entity all[2 * THINGS]; // Whatever either world has, and where a frame has it from
static int from_side[2 * THINGS], count;

static int place_in_all(const purr_entity e)
{
    for (int k = 0; k < count && !purr_entity_is_null(e); k++) {
        if (purr_entity_equal(all[k], e)) return k;
    }
    return -1;
}

static const purr_world *from(const int id)
{
    return side[id] == CONFIRMED ? &confirmed : &predicted;
}

static bool is_far(const purr_world *w, const purr_entity e)
{
    return purr_entity_alive(&w->entities, e) && purr_has_purr_far(w, e);
}

// Which of the two worlds each thing is shown from, or neither: as predict_draw_objects_test.c has it. What's confirmed is
// shown as predicted where the predicted ticks ended what it's under, and what a predicted one is under is always shown
static void find_things(const purr_player_id me)
{
    memset(thing, 0, sizeof thing);
    for (int k = 0; k < THINGS; k++) side[k] = NOWHERE;
    purr_world_copy(&tags, &confirmed);
    purr_game_api.predict_far(&tags, me, NULL);
    purr_world_copy(&ahead, &predicted);
    // (With a range, what a predicted tick made near stays near until it is confirmed, wherever that goes)
    if (purr_game_api.predict_ahead) purr_game_api.predict_ahead(&ahead, &confirmed, me, NULL);
    else purr_game_api.predict_far(&ahead, me, NULL);
    count = 0;
    for (int n = 0; n < 2; n++) {
        const purr_world *const w = n ? &confirmed : &predicted;
        for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, i);
            if (purr_entity_is_null(e) || !purr_entity_alive(&w->entities, e) || !purr_has_Thing(w, e)) continue; // (Not the scene's own)
            const bool there = purr_entity_alive(&confirmed.entities, e), guessed = purr_entity_alive(&predicted.entities, e);
            if (n && guessed) continue;
            int shown = there && (guessed || is_far(&tags, e)) ? CONFIRMED : NOWHERE;
            if (guessed && !is_far(&predicted, e)) shown = !there && e.birth >= confirmed.purr_identity_clock && is_far(&ahead, e) ? NOWHERE : PREDICTED;
            all[count] = e;
            from_side[count++] = shown;
        }
    }
    for (bool again = true; again;) {
        again = false;
        for (int k = 0; k < count; k++) {
            if (from_side[k] == NOWHERE) continue;
            const int up = place_in_all(links_of(from_side[k] == CONFIRMED ? &confirmed : &predicted, all[k]).parent);
            if (up < 0 || from_side[up] != NOWHERE) continue;
            orphans += from_side[k] == CONFIRMED;
            if (from_side[k] == CONFIRMED) from_side[k] = purr_entity_alive(&predicted.entities, all[k]) ? PREDICTED : NOWHERE;
            else from_side[up] = PREDICTED;
            again = true;
        }
    }
    for (int k = 0; k < count; k++) {
        // (Two that were made in one tick of each can be one entity, with an id in each)
        const bool guessed = purr_entity_alive(&predicted.entities, all[k]);
        const int id = purr_get_Thing(from_side[k] == CONFIRMED || !guessed ? &confirmed : &predicted, all[k]).id;
        thing[id] = all[k];
        side[id] = from_side[k];
    }
}

static int id_of(const purr_entity e)
{
    for (int k = 0; k < THINGS && !purr_entity_is_null(e); k++) {
        if (purr_entity_equal(thing[k], e)) return k;
    }
    return -1;
}

// What a thing is under in the world it's shown from, or -1: none, or one that isn't shown
static int wanted_parent(const int id)
{
    const int up = id_of(links_of(from(id), thing[id]).parent);
    return up >= 0 && side[up] != NOWHERE ? up : -1;
}

// What `id` came to be under as it was shown, and whether that's as it should be. A thing of the confirmed world alone may
// be under none where it would be under itself, and of each such ring one alone is.
static int parent_shown(const int id, const int shown)
{
    const int want = wanted_parent(id);
    if (shown == want) return shown;
    if (shown >= 0 || side[id] != CONFIRMED) return -2;
    int at = want;
    for (int left = THINGS; left && at >= 0 && at != id; left--) at = wanted_parent(at);
    return at == id ? -1 : -2;
}

static purr_float3 place_of(int id, const int *up)
{
    purr_float3 place = {0};
    for (int left = THINGS; left && id >= 0; left--) {
        const purr_float3 on = purr_get_Transform(from(id), thing[id]).localPosition;
        place.x += on.x;
        place.y += on.y;
        place.z += on.z;
        id = up[id];
    }
    return place;
}

// Which child of its parent a thing is, in a world: 1 for the first, which has nothing linked after it
static int rank_in(const purr_world *w, const purr_entity e)
{
    int rank = 1;
    for (purr_entity at = links_of(w, e).next; !purr_entity_is_null(at) && rank < THINGS; at = links_of(w, at).next) rank++;
    return rank;
}

static bool under_one(const purr_world *w, const int j, const int k)
{
    const purr_entity parent = links_of(w, thing[j]).parent;
    return !purr_entity_is_null(parent) && purr_entity_equal(parent, links_of(w, thing[k]).parent);
}


// Whether the predicted ticks put `k` after one that the confirmed world has before it, as `j` or beyond `j`
static bool moved_past(const int j, const int k, const int *up)
{
    for (int n = 0; n < THINGS; n++) {
        if (side[n] != NOWHERE && up[n] == up[k] && under_one(&predicted, n, k) && under_one(&confirmed, n, k) && rank_in(&confirmed, thing[n]) >= rank_in(&confirmed, thing[j])
            && rank_in(&predicted, thing[n]) < rank_in(&predicted, thing[k])) return true;
    }
    return false;
}

static void check_shown(const purr_player_id me)
{
    find_things(me);
    memset(&local.Seen, 0, sizeof local.Seen);
    purr_frame(&predicted, NULL, 1, &confirmed, NULL, 1, &local, &views);
    const Seen *const seen = &local.Seen;
    int up[THINGS];
    for (int k = 0; k < THINGS; k++) {
        up[k] = -1;
        PURR_REQUIRE(seen->shown.at[k] == (side[k] != NOWHERE));
        if (side[k] == NOWHERE) {
            PURR_CHECK(!seen->listed.at[k]);
            continue;
        }
        up[k] = parent_shown(k, id_of(seen->under.at[k]));
        PURR_REQUIRE(up[k] != -2 && purr_entity_is_null(seen->under.at[k]) == (up[k] < 0));
        rings += up[k] < 0 && wanted_parent(k) >= 0;
        const int other = id_of(links_of(side[k] == CONFIRMED ? &predicted : &confirmed, thing[k]).parent);
        apart += other != up[k];
        if (up[k] >= 0) *(side[k] == CONFIRMED ? &far_below : &near_below) += side[up[k]] != side[k];
    }
    for (int k = 0; k < THINGS; k++) {
        if (side[k] == NOWHERE) continue;
        int at = up[k], others = 0;
        for (int left = THINGS; left && at >= 0; left--) at = up[at];
        PURR_REQUIRE(at < 0); // Nothing is under itself
        if (up[k] < 0 && wanted_parent(k) >= 0) {
            for (at = wanted_parent(k); at != k; at = wanted_parent(at)) others += up[at] < 0;
        }
        PURR_CHECK(!others);
        const purr_float3 place = place_of(k, up), saw = seen->place.at[k];
        PURR_CHECK(fabsf(place.x - saw.x) < 0.01f && fabsf(place.y - saw.y) < 0.01f && fabsf(place.z - saw.z) < 0.01f);
        // Among its parent's children once, in the order of the world it's shown from, and of both where they can agree
        PURR_CHECK(seen->listed.at[k] == (up[k] >= 0));
        const int beside = id_of(seen->beside.at[k]);
        PURR_CHECK(beside < 0 ? purr_entity_is_null(seen->beside.at[k]) : up[k] >= 0 && up[beside] == up[k] && seen->rank.at[beside] == seen->rank.at[k] + 1);
        if (up[k] < 0) continue;
        PURR_CHECK(id_of(seen->by.at[k]) == up[k]);
        for (int j = 0; j < THINGS; j++) {
            if (j == k || side[j] == NOWHERE || up[j] != up[k]) continue;
            PURR_CHECK(seen->rank.at[j] != seen->rank.at[k]);
            if (side[j] == side[k]) PURR_CHECK((rank_in(from(k), thing[j]) < rank_in(from(k), thing[k])) == (seen->rank.at[j] < seen->rank.at[k]));
            else if (side[j] == CONFIRMED && under_one(&confirmed, j, k) && rank_in(&confirmed, thing[j]) > rank_in(&confirmed, thing[k]) && !moved_past(j, k, up)) {
                mixed++;
                PURR_CHECK(seen->rank.at[j] > seen->rank.at[k]);
            }
        }
    }

    packet.far_world = &confirmed;
    packet.far_alpha = 1;
    purr_game_embed.view(&predicted, NULL, 1, &local, 0, &packet);
    bool told[THINGS] = {0};
    const uint32_t sent = purr_packet_entities(packet.bytes, packet.size);
    for (uint32_t i = 0; i < sent; i++) {
        const int id = id_of(purr_packet_entity(packet.bytes, packet.size, i, NULL));
        if (id < 0) continue; // (The scene's own)
        uint32_t parent;
        memcpy(&parent, packet.bytes + PURR_PACKET_HEADER + (size_t)i * PURR_PACKET_ENTITY + 24u, sizeof parent);
        PURR_CHECK(id_of(parent < sent ? purr_packet_entity(packet.bytes, packet.size, parent, NULL) : (purr_entity){0}) == up[id]);
        told[id] = true;
    }
    for (int k = 0; k < THINGS; k++) PURR_CHECK(told[k] == (side[k] != NOWHERE));
}

static void begin(void)
{
    purr_world_init(&start, 1.0f / 60.0f);
    purr_world_tick(&start);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    purr_world_copy(&predicted, &start);
    purr_world_copy(&confirmed, &start);
    find_things(purr_player_from_index(0));
}

static void end(void)
{
    purr_packet_free(&packet);
    memset(&packet, 0, sizeof packet);
    purr_local_free(&local);
    purr_world *const worlds[] = {&start, &predicted, &confirmed, &tags, &ahead};
    for (int i = 0; i < 5; i++) purr_world_free(worlds[i]);
}

static void tick_with(purr_world *w, const Order order)
{
    w->Orders.all.at[0] = order;
    w->purr_predicting = false;
    purr_world_tick(w);
}

static void put(purr_world *w, const int id, const int under)
{
    tick_with(w, (Order){.what = What_Put, .of = thing[id], .under = under < 0 ? (purr_entity){0} : thing[under]});
}

static void tag(void)
{
    purr_game_api.predict_far(&predicted, purr_player_from_index(0), NULL);
}

// The player takes what was under the other player, and has put down what it had
PURR_TEST(predict_drawn_links_taken)
{
    const purr_player_id me = purr_player_from_index(0);
    begin();
    put(&start, 3, 1);
    put(&start, 4, 0);
    purr_world_copy(&predicted, &start);
    purr_world_copy(&confirmed, &start);
    put(&predicted, 3, 0);
    put(&predicted, 4, -1);
    tag();
    check_shown(me);
    PURR_CHECK(side[3] == PREDICTED && purr_entity_equal(local.Seen.under.at[3], thing[0]));
    PURR_CHECK(fabsf(local.Seen.place.at[3].x - 500.75f) < 0.01f); // (Its place on the player. On the other one it was at 1000.75)
#ifndef OWNED
    PURR_CHECK(side[4] == PREDICTED && purr_entity_is_null(local.Seen.under.at[4])); // (With Owned it's nobody's now, and as confirmed)
#endif
    // ...and the confirmed world has it so too
    put(&confirmed, 3, 0);
    check_shown(me);
    PURR_CHECK(purr_entity_equal(local.Seen.under.at[3], thing[0]));
    end();
}

// What's far is shown from a confirmed world some ticks older than the one the predicted ticks began from
PURR_TEST(predict_drawn_links_older_confirmed)
{
    begin();
    put(&start, 5, 7);
    purr_world_copy(&predicted, &start);
    purr_world_copy(&confirmed, &start);
    put(&predicted, 5, 9);
    tag();
    check_shown(purr_player_from_index(0));
    PURR_CHECK(side[5] == CONFIRMED && purr_entity_equal(local.Seen.under.at[5], thing[7]));
    PURR_CHECK(fabsf(local.Seen.place.at[5].x - 1003.0f) < 0.01f);
    end();
}

// The player just got on something it doesn't predict, which the confirmed world has on the player
PURR_TEST(predict_drawn_links_ring)
{
    begin();
    rings = 0;
    tag();
    put(&predicted, 0, 9);
    check_shown(purr_player_from_index(0));
    PURR_CHECK(side[0] == PREDICTED && side[9] == CONFIRMED && purr_entity_equal(local.Seen.under.at[0], thing[9]));
    put(&confirmed, 9, 0);
    check_shown(purr_player_from_index(0));
    PURR_CHECK(purr_entity_equal(local.Seen.under.at[0], thing[9]) && purr_entity_is_null(local.Seen.under.at[9]));
    PURR_CHECK(rings == 1);
    end();
}

static void random_ticks(purr_world *w, const uint32_t ticks, int *made, const int last)
{
    for (uint32_t t = 0; t < ticks; t++) {
        for (int k = 0; k < 4; k++) {
            Order order = {.what = any(3) ? What_Put : 1 + (int32_t)any(4), .of = thing[any(THINGS)], .under = thing[any(THINGS)], .number = (int32_t)any(9)};
            if (!any(3)) order.under = thing[any(2)];
            if (order.what == What_Destroy && (purr_entity_equal(order.of, thing[0]) || any(2))) order.what = What_Nothing;
            if (order.what == What_Spawn) {
                order.of = (purr_entity){0};
                order.number = *made;
                if (*made < last) ++*made;
                else order.what = What_Nothing;
            }
            w->Orders.all.at[k] = order;
        }
        w->purr_predicting = false;
        purr_world_tick(w);
    }
}

PURR_TEST(predict_drawn_links_random)
{
    const purr_player_id me = purr_player_from_index(0);
    begin();
    apart = rings = orphans = mixed = far_below = near_below = 0;
    for (int round = 0; round < 1500; round++) {
        seed = (uint64_t)round * UINT64_C(0x9E3779B97F4A7C15) + 1u;
        int first = 40, guess = 56, sure = 76; // Things made in one world have ids of their own
        purr_world_copy(&predicted, &start);
        find_things(me);
        random_ticks(&predicted, any(6), &first, 56);
        purr_world_copy(&confirmed, &predicted);
        find_things(me);
        random_ticks(&confirmed, any(3), &sure, THINGS);
        random_ticks(&predicted, any(3), &guess, 76);
        tag();
        if (any(2)) random_ticks(&predicted, 1, &guess, 76); // A predicted tick after the one the tags are of
        const int one = any(2) ? 0 : (int)any(40), other = 2 + (int)any(38); // ...and two that were each put under the other, or one under what's gone
        if (!any(3) && one != other) {
            const int gone = (int)any(3);
            if (gone != 1) put(&predicted, one, other);
            if (gone != 2) put(&confirmed, gone ? one : other, gone ? other : one);
            if (gone) tick_with(gone == 1 ? &predicted : &confirmed, (Order){.what = What_Destroy, .of = thing[other]});
        }
        check_shown(me);
    }
    // (Rings, and both worlds' children in turn under one, don't come up in every round)
    PURR_CHECK(apart > 1000 && rings > 5 && orphans > 0 && mixed > 100 && far_below > 100 && near_below > 100);
    end();
}
