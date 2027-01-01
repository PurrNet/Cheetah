#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// What players are told of waits that keep objects (objects_hidden_waits.purr), a server and two players' machines a tick
// at a time, as visibility_waits_test.c does for waits that keep anything else: a machine that's told a wait goes on with
// it alone, and every tick it needed help in is counted.

enum { PLAYERS = 2 };
enum { ASK_WEAR = 1, ASK_LET, ASK_GUARD, ASK_OWN, ASK_ALL, ASK_DEEP, ASK_PAIR, ASK_MAYBE, ASK_MAKE, ASK_TAKE, ASK_DIG, ASK_BURY, ASK_HIT, ASK_SWAP,
       ASK_OTHER, ASK_FRESH, ASK_SHARE, ASK_READ, ASK_CALLED, ASK_SNEAK, ASK_SNEAKS, ASKS };

typedef struct match {
    purr_world server, before;
    purr_world client[PLAYERS], confirmed[PLAYERS], own[PLAYERS];
    uint32_t repairs[PLAYERS];
    uint64_t bytes[PLAYERS]; // Of the repairs
    bool whole;
    bool shown;       // Player 1 sees the buried one
    bool sent_hidden; // An object nothing player 1 sees has was in what they were sent
} match;

static bool contains(const uint8_t *bytes, const uint32_t size, const void *what, const size_t count)
{
    for (uint32_t i = 0; (uint64_t)i + count <= size; i++) if (!memcmp(bytes + i, what, count)) return true;
    return false;
}

static uint64_t live_bytes(const purr_world *world)
{
    uint64_t bytes = 0;
    if (world->heap.all)
        for (uint32_t slot = 0; slot < purr_heap_count; slot++) bytes += world->heap.all[slot].taken;
    return bytes;
}

static uint64_t hash_of(const purr_world *w, const int player) { return purr_game_api.client_hash(w, purr_player_from_index(player)); }

static uint32_t live_objects(const purr_world *w) { return w->purr_stores[0].live_count; }

static int64_t key_in(const purr_world *w, const Item item) { return *(const int64_t *)purr_objects_read_at(&w->purr_stores[0], 3u, 8u, item.id); }

static bool in_list(const purr_list list, const uint32_t id)
{
    for (int32_t i = 0; i < purr_list_count(list); i++) if (((const Item *)purr_list_at(list, i, sizeof(Item)))->id == id) return true;
    return false;
}

// Whether something player 1 sees has the object
static bool seen(const match *m, const uint32_t id)
{
    const purr_world *w = &m->server;
    const Pack open = purr_get_Pack(w, w->Pieces.open), buried = purr_get_Pack(w, w->Pieces.buried);
    return open.item.id == id || in_list(open.more, id) || purr_get_Pack(w, w->Pieces.chest).item.id == id || in_list(w->Board.items, id)
        || (m->shown && (buried.item.id == id || in_list(buried.more, id)));
}

// What player 1 was sent says no object that nothing they see has
static void look_for_hidden(match *m, const int player, const uint8_t *bytes, const uint32_t size)
{
    if (player != 1) return;
    purr_text_use(&m->server.heap, NULL);
    for (uint32_t id = 1; id <= m->server.purr_stores[0].count; id++) {
        const int64_t key = key_in(&m->server, (Item){id});
        if (key && !seen(m, id) && contains(bytes, size, &key, sizeof key)) m->sent_hidden = true;
    }
}

static bool join(match *m, const int player)
{
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(&m->server, purr_player_from_index(player), &size);
    purr_world_free(&m->client[player]);
    const bool ok = bytes && purr_game_api.load_client_state(&m->client[player], bytes, size)
        && hash_of(&m->client[player], player) == hash_of(&m->server, player);
    look_for_hidden(m, player, bytes, size);
    free(bytes);
    return ok;
}

static bool begin(match *m, const bool whole)
{
    memset(m, 0, sizeof *m);
    m->whole = whole;
    purr_world_init(&m->server, 0.1f);
    purr_world_tick(&m->server);
    purr_world_tick(&m->server);
    return join(m, 0) && join(m, 1);
}

static void end(match *m)
{
    purr_world_free(&m->server);
    purr_world_free(&m->before);
    for (int i = 0; i < PLAYERS; i++) {
        purr_world_free(&m->client[i]);
        purr_world_free(&m->confirmed[i]);
        purr_world_free(&m->own[i]);
    }
}

static bool repair(match *m, const int i)
{
    const purr_player_id player = purr_player_from_index(i);
    purr_client_sums sums = {.count = PURR_CLIENT_GROUPS_MOST};
    uint8_t apart[PURR_CLIENT_GROUPS_MOST / 8u] = {0};
    if (!purr_game_api.client_changes_sums(&m->own[i], &m->client[i], player, &sums)) return false;
    purr_writer plan = {.grows = true}, now = {.grows = true}, was = {.grows = true};
    uint32_t changed = 0;
    bool ok = purr_game_api.client_changes(&m->server, &m->before, &m->server, player, purr_game_api.client_rows(&m->before), m->whole ? NULL : &sums, m->whole ? NULL : apart,
                                           &plan, &now, &was, &changed, NULL);
    if (!m->whole) {
        purr_world_copy(&m->confirmed[i], &m->client[i]);
        purr_world_copy(&m->client[i], &m->own[i]);
        ok = ok && purr_game_api.client_changes_back(&m->client[i], &m->confirmed[i], player, apart, sums.count);
    }
    look_for_hidden(m, i, now.data, now.size);
    m->bytes[i] += plan.size + now.size;
    ok = ok && purr_game_api.apply_client_changes(&m->client[i], plan.data, plan.size, now.data, now.size, was.data, was.size)
        && hash_of(&m->client[i], i) == hash_of(&m->server, i);
    if (ok && !m->whole && purr_game_api.client_doubt_waits) purr_game_api.client_doubt_waits(&m->client[i], &m->own[i], &m->confirmed[i], player);
    free(plan.data);
    free(now.data);
    free(was.data);
    return ok;
}

// One tick of everybody's. `ask`: what the tick has to do on the server, and `guess` on the players' machines
static bool tick_guessed(match *m, const int ask, const int guess)
{
    purr_world_copy(&m->before, &m->server);
    m->server.Say.ask = ask;
    purr_world_tick(&m->server);
    m->server.Say.again = 0; // (So nothing but what it started differs)
    if (ask == ASK_DIG || ask == ASK_BURY) m->shown = ask == ASK_DIG;
    bool ok = true;
    for (int i = 0; i < PLAYERS; i++) {
        purr_world_copy(&m->own[i], &m->client[i]);
        m->own[i].Say.ask = guess;
        purr_world_tick(&m->own[i]);
        m->own[i].Say.again = 0;
        if (hash_of(&m->own[i], i) == hash_of(&m->server, i)) purr_world_copy(&m->client[i], &m->own[i]);
        else {
            m->repairs[i]++;
            ok = repair(m, i) && ok;
        }
    }
    return ok;
}

// `known`: the players' machines do it themselves
static bool tick(match *m, const int ask, const bool known) { return tick_guessed(m, ask, known ? ask : 0); }

static bool ticks(match *m, const int count)
{
    bool ok = true;
    for (int i = 0; i < count; i++) ok = tick(m, 0, true) && ok;
    return ok;
}

static Pack pack_of(const purr_world *w, const purr_entity e)
{
    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);
    return purr_get_Pack(w, e);
}

// ...nor what was put in an object by what the player doesn't see, where the wait read it from there
PURR_TEST(objects_hidden_waits_say_nothing_that_was_put_in_an_object_unseen)
{
    static const int asks[] = {ASK_SNEAK, ASK_SNEAKS};
    for (int k = 0; k < 2; k++) {
        match m;
        PURR_REQUIRE(begin(&m, false));
        PURR_CHECK(tick(&m, asks[k], true) && ticks(&m, 3));
        uint32_t size = 0;
        uint8_t *bytes = purr_game_api.client_state(&m.server, purr_player_from_index(0), &size);
        PURR_CHECK(contains(bytes, size, "HIDDEN-NAME", 11));
        free(bytes);
        bytes = purr_game_api.client_state(&m.server, purr_player_from_index(1), &size);
        PURR_CHECK(!contains(bytes, size, "HIDDEN-NAME", 11));
        free(bytes);
        PURR_CHECK(ticks(&m, 6));
        PURR_CHECK(pack_of(&m.client[1], m.client[1].Pieces.chest).seen == pack_of(&m.server, m.server.Pieces.chest).seen);
        end(&m);
    }
}

// One a player's machine guessed wrong is over there after a while, and its object with it
PURR_TEST(objects_hidden_waits_one_guessed_wrong_lets_go_of_its_object)
{
    static const int asks[] = {ASK_OWN, ASK_WEAR, ASK_ALL, ASK_TAKE, ASK_SNEAKS};
    for (int whole = 0; whole < 2; whole++) {
        match m;
        PURR_REQUIRE(begin(&m, whole != 0));
        for (int i = 0; i < 40; i++) {
            PURR_REQUIRE(tick_guessed(&m, 0, asks[i % 5]) && ticks(&m, 3));
            if (i % 5 == 4) PURR_REQUIRE(ticks(&m, 12) && tick(&m, ASK_LET, true) && ticks(&m, 1)); // (The Pack lets go of it)
        }
        PURR_CHECK(ticks(&m, 20));
        for (int i = 0; i < PLAYERS; i++) PURR_CHECK(live_objects(&m.client[i]) + (i ? 2u : 0u) == live_objects(&m.server)); // (The Vault's and the buried one's)
        end(&m);
    }
}

// Any of it at any tick, known to the players' machines or not, or something else than they took it for, joined again at
// times: each always has what the server says it has, and nothing piles up
PURR_TEST(objects_hidden_waits_whatever_happens)
{
    for (int whole = 0; whole < 2; whole++) {
        for (uint32_t seed = 1; seed <= 6; seed++) {
            match m;
            PURR_REQUIRE(begin(&m, whole != 0));
            uint32_t dice = seed * 7919u;
            for (int i = 0; i < 500; i++) {
                dice = dice * 1664525u + 1013904223u;
                const uint32_t r = dice >> 8;
                const int ask = i > 440 || r % 3u ? 0 : (int)(r / 3u % (uint32_t)(ASKS - 1)) + 1;
                const int wrong = i > 440 || r / 128u % 3u ? 0 : (int)(r / 64u % (uint32_t)(ASKS - 1)) + 1;
                PURR_REQUIRE(tick_guessed(&m, ask, (r >> 12) % 4u != 0 ? ask : wrong));
                if ((r >> 16) % 50u == 0) PURR_REQUIRE(join(&m, (int)(r >> 15 & 1u)));
            }
            for (int i = 0; i < PLAYERS; i++) {
                const uint32_t had = m.repairs[i];
                PURR_CHECK(ticks(&m, 5) && m.repairs[i] == had);
                PURR_CHECK(live_objects(&m.client[i]) <= live_objects(&m.server)); // (Not those only player 0's Vault has)
            }
            PURR_CHECK(live_objects(&m.server) < 40u && live_bytes(&m.server) < 65536u);
            PURR_CHECK(!m.sent_hidden);
            end(&m);
        }
    }
}
