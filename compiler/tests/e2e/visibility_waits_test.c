#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// What players are told of the match's waits (visibility_waits.purr), a server and two players' machines a tick at a
// time. A machine runs each tick itself, and where that comes out otherwise than what the server has for it, it takes the
// server's changes as a session has it: over its own run of the tick, or (`whole`) over the world it confirmed before.
// So a machine that's told a wait goes on with it alone, and every tick it needed help in is counted.

enum { PLAYERS = 2 };
enum { ASK_GLOW = 1, ASK_GLOW_BURIED, ASK_DIG, ASK_GUARD, ASK_SPY, ASK_FOLLOW, ASK_FOLLOW_BURIED, ASK_ORDER, ASK_KEEP, ASK_DOUSE,
       ASK_KEEP_BURIED, ASK_BUILD, ASK_FINISH, ASK_RECITE, ASK_CHAIN, ASK_CLEAR, ASK_LAMPS, ASK_SNUFF, ASK_DEEP, ASK_DICE, ASK_QUIET, ASK_HUSH, ASK_BURY,
       ASK_BLINK, ASK_SHAKE, ASK_FRET, ASK_BROOD };
enum { NOT_KEPT = 3, RUNNING = 1, COMPLETED = 2, CANCELLED = 3 }; // What code finds of a handle

typedef struct match {
    purr_world server, before;
    purr_world client[PLAYERS], confirmed[PLAYERS], own[PLAYERS];
    uint32_t repairs[PLAYERS];
    purr_entity stirred; // Something no machine but the server's knows of changes this one in every tick
    bool whole;
    uint32_t behind; // Lamps whose number player 1's own run of the last tick came to otherwise than the server's
    bool sent_hidden; // The Vault's words were in what player 1 was sent
} match;

static bool contains(const uint8_t *bytes, const uint32_t size, const char *text)
{
    const size_t count = strlen(text);
    for (uint32_t i = 0; (uint64_t)i + count <= size; i++) {
        if (bytes[i] == (uint8_t)text[0] && !memcmp(bytes + i, text, count)) return true;
    }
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

// The player joins now: their machine has what they may have of the server's world, and nothing of its own
static bool join(match *m, const int player, const char *text)
{
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(&m->server, purr_player_from_index(player), &size);
    purr_world_free(&m->client[player]);
    const bool ok = bytes && purr_game_api.load_client_state(&m->client[player], bytes, size)
        && hash_of(&m->client[player], player) == hash_of(&m->server, player);
    if (player == 1 && contains(bytes, size, "HIDDEN-VAULT-WORDS")) m->sent_hidden = true;
    const bool has = !text || contains(bytes, size, text);
    free(bytes);
    return ok && has;
}

static bool begin(match *m, const bool whole)
{
    memset(m, 0, sizeof *m);
    m->whole = whole;
    purr_world_init(&m->server, 0.1f);
    purr_world_tick(&m->server);
    purr_world_tick(&m->server);
    return join(m, 0, NULL) && join(m, 1, NULL);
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
    if (i == 1 && contains(now.data, now.size, "HIDDEN-VAULT-WORDS")) m->sent_hidden = true;
    ok = ok && purr_game_api.apply_client_changes(&m->client[i], plan.data, plan.size, now.data, now.size, was.data, was.size)
        && hash_of(&m->client[i], i) == hash_of(&m->server, i);
    if (ok && !m->whole) purr_game_api.client_doubt_waits(&m->client[i], &m->own[i], &m->confirmed[i], player);
    free(plan.data);
    free(now.data);
    free(was.data);
    return ok;
}

static uint32_t lamps_behind(const purr_world *own, const purr_world *server)
{
    uint32_t behind = 0;
    for (uint32_t row = 0; row < server->arch1_Lamp_Visibility.count; row++) {
        const purr_entity e = *(const purr_entity *)purr_table_get(&server->arch1_Lamp_Visibility, &purr_columns_arch1_Lamp_Visibility, row, 0);
        if (!purr_row_gone(&e)) behind += purr_get_Lamp(own, e).number != purr_get_Lamp(server, e).number;
    }
    return behind;
}

// One tick of everybody's. `ask`: what the tick has to do on the server, and `guess` on the players' machines
static bool tick_guessed(match *m, const int ask, const int guess)
{
    purr_world_copy(&m->before, &m->server);
    m->server.Say.ask = ask;
    if (!purr_entity_is_null(m->stirred)) {
        purr_text_use(&m->server.heap, NULL);
        Body body = purr_get_Body(&m->server, m->stirred);
        body.value++;
        purr_set_Body(&m->server, m->stirred, body);
    }
    purr_world_tick(&m->server);
    m->server.Say.again = 0; // (So nothing but what it started differs)
    bool ok = true;
    for (int i = 0; i < PLAYERS; i++) {
        purr_world_copy(&m->own[i], &m->client[i]);
        m->own[i].Say.ask = guess;
        purr_world_tick(&m->own[i]);
        m->own[i].Say.again = 0;
        if (i == 1) m->behind = lamps_behind(&m->own[1], &m->server);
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

static Body body_of(const purr_world *w, const purr_entity e)
{
    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);
    return purr_get_Body(w, e);
}

static Seen look(const purr_world *w)
{
    purr_local local = {0};
    purr_views views = {0};
    purr_local_init(&local);
    purr_frame(w, NULL, 1, NULL, NULL, 1, &local, &views);
    const Seen seen = local.Seen;
    purr_local_free(&local);
    return seen;
}

static bool same_seen(const purr_world *a, const purr_world *b)
{
    const Seen x = look(a), y = look(b);
    return x.glowing == y.glowing && x.build == y.build && x.lamps == y.lamps;
}

// One started by a tick every machine ran needs nothing sent, and one a player joins in the middle of is in what they're
// sent, with what it goes on with alone
PURR_TEST(visibility_waits_a_player_who_joins_goes_on_with_them)
{
    match m;
    PURR_REQUIRE(begin(&m, false));
    PURR_CHECK(tick(&m, ASK_GLOW, true) && ticks(&m, 4));
    PURR_CHECK(m.repairs[0] == 0 && m.repairs[1] == 0);
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(&m.server, purr_player_from_index(1), &size);
    PURR_CHECK(contains(bytes, size, "GLOW-LABEL") && !contains(bytes, size, "GLOW-LABEL-SPENT")); // (It's done with that)
    free(bytes);
    PURR_CHECK(join(&m, 1, NULL));
    PURR_CHECK(ticks(&m, 12));
    PURR_CHECK(m.repairs[0] == 0 && m.repairs[1] == 0);
    // Each of six steps adds the label's length and its number, after the label and "-SPENT" at once
    PURR_CHECK(body_of(&m.server, m.server.Pieces.open).value == 16 + 6 * 10 + 15);
    PURR_CHECK(body_of(&m.client[1], m.client[1].Pieces.open).value == 91);
    PURR_CHECK(m.client[1].purr_tasks_function_Glow.count == 0);
    end(&m);
}

// ...and so are waits in what comes into a player's sight
PURR_TEST(visibility_waits_come_into_sight_with_their_object)
{
    for (int whole = 0; whole < 2; whole++) {
        match m;
        PURR_REQUIRE(begin(&m, whole != 0));
        PURR_CHECK(tick(&m, ASK_GLOW_BURIED, true) && ticks(&m, 3));
        PURR_CHECK(m.repairs[0] == 0 && m.repairs[1] == 0);
        PURR_CHECK(m.server.purr_tasks_function_Glow.count == 1 && m.client[1].purr_tasks_function_Glow.count == 0);
        PURR_CHECK(tick(&m, ASK_DIG, false));
        PURR_CHECK(m.repairs[1] == 1 && m.client[1].purr_tasks_function_Glow.count == 1);
        const uint32_t others = m.repairs[0];
        PURR_CHECK(ticks(&m, 12));
        PURR_CHECK(m.repairs[1] == 1 && m.repairs[0] == others);
        PURR_CHECK(body_of(&m.client[1], m.client[1].Pieces.buried).value == 200 + 91);
        end(&m);
    }
}

// One the player's machine never knew was started costs a repair where it first does something, and then it's theirs
PURR_TEST(visibility_waits_one_started_unseen_is_told_where_it_shows)
{
    for (int whole = 0; whole < 2; whole++) {
        match m;
        PURR_REQUIRE(begin(&m, whole != 0));
        PURR_CHECK(tick(&m, ASK_GLOW, false)); // It adds to the body as it starts
        for (int i = 0; i < PLAYERS; i++) PURR_CHECK(m.repairs[i] == 1);
        PURR_CHECK(ticks(&m, 14));
        for (int i = 0; i < PLAYERS; i++) PURR_CHECK(m.repairs[i] == 1 && body_of(&m.client[i], m.client[i].Pieces.open).value == 91);
        PURR_CHECK(tick(&m, ASK_ORDER, false)); // ...and these say nothing until they go on
        for (int i = 0; i < PLAYERS; i++) PURR_CHECK(m.repairs[i] == 1);
        PURR_CHECK(ticks(&m, 9));
        for (int i = 0; i < PLAYERS; i++) PURR_CHECK(m.repairs[i] == 2 && purr_list_count(m.client[i].Tally.order) == 12);
        end(&m);
    }
}

// What a hidden component says is told, in a wait, to those who see the component; and what another entity's says, to
// nobody: that one's effects are put right
PURR_TEST(visibility_waits_hold_nothing_a_player_may_not_have)
{
    for (int whole = 0; whole < 2; whole++) {
        match m;
        PURR_REQUIRE(begin(&m, whole != 0));
        PURR_CHECK(tick(&m, ASK_GUARD, true));
        PURR_CHECK(join(&m, 0, "HIDDEN-VAULT-WORDS-KEPT") && join(&m, 1, NULL));
        PURR_CHECK(ticks(&m, 5));
        PURR_CHECK(m.repairs[0] == 0 && m.repairs[1] == 1); // Its body changed by the length of words it doesn't know
        PURR_CHECK(body_of(&m.client[1], m.client[1].Pieces.chest).value == 100 + 23);
        PURR_CHECK(tick(&m, ASK_SPY, true));
        PURR_CHECK(join(&m, 0, NULL) && join(&m, 1, NULL));
        PURR_CHECK(m.client[0].purr_tasks_function_Spy.count == 0 && m.client[1].purr_tasks_function_Spy.count == 0);
        PURR_CHECK(ticks(&m, 10));
        PURR_CHECK(m.repairs[0] == 3 && m.repairs[1] == 4);
        PURR_CHECK(!m.sent_hidden);
        end(&m);
    }
}

// One that names an entity is told to those who see it too, for as long as it needs it
PURR_TEST(visibility_waits_name_only_what_a_player_sees)
{
    match m;
    PURR_REQUIRE(begin(&m, false));
    PURR_CHECK(tick(&m, ASK_FOLLOW, true) && join(&m, 1, NULL));
    PURR_CHECK(m.client[1].purr_tasks_function_Follow.count == 1);
    PURR_CHECK(ticks(&m, 7) && m.repairs[0] == 0 && m.repairs[1] == 0);
    PURR_CHECK(tick(&m, ASK_FOLLOW_BURIED, true) && join(&m, 0, NULL) && join(&m, 1, NULL));
    PURR_CHECK(m.client[0].purr_tasks_function_Follow.count == 1 && m.client[1].purr_tasks_function_Follow.count == 0);
    PURR_CHECK(ticks(&m, 7));
    PURR_CHECK(m.repairs[0] == 0 && m.repairs[1] == 1); // Told once it's done with the entity
    PURR_CHECK(m.client[1].Tally.followed == 2);
    end(&m);
}

// Those of one tick go on in the order they started in, on a machine that was told some of them and has others itself
PURR_TEST(visibility_waits_go_on_in_the_order_they_started)
{
    match m;
    PURR_REQUIRE(begin(&m, false));
    PURR_CHECK(tick(&m, ASK_ORDER, true) && ticks(&m, 1) && join(&m, 1, NULL));
    // (A second three, started between the first ones' steps)
    PURR_CHECK(tick(&m, ASK_ORDER, true) && ticks(&m, 1) && join(&m, 0, NULL) && ticks(&m, 9));
    PURR_CHECK(m.repairs[0] == 0 && m.repairs[1] == 0);
    PURR_REQUIRE(purr_list_count(m.server.Tally.order) == 24);
    end(&m);
}

// Waits inside waits, and dice rolled between them
PURR_TEST(visibility_waits_inside_waits_and_their_dice)
{
    for (int at = 1; at < 12; at++) {
        match m;
        PURR_REQUIRE(begin(&m, false));
        PURR_CHECK(tick(&m, ASK_DEEP, true) && tick(&m, ASK_DICE, true) && ticks(&m, at) && join(&m, 1, NULL) && ticks(&m, 14 - at));
        PURR_CHECK(m.repairs[0] == 0 && m.repairs[1] == 0);
        PURR_CHECK(body_of(&m.client[1], m.client[1].Pieces.open).value == 13 + 23 && m.client[1].Tally.rolled == m.server.Tally.rolled);
        PURR_CHECK(m.client[1].purr_tasks_function_Outer.count == 0 && m.client[1].purr_tasks_function_Roll.count == 0);
        end(&m);
    }
}

// A kept task's handle is the same on every machine, whoever ran its start: code there finds it running, ends it, and
// waits for it
PURR_TEST(visibility_waits_a_kept_handle_is_everyones)
{
    for (int whole = 0; whole < 2; whole++) {
        match m;
        PURR_REQUIRE(begin(&m, whole != 0));
        PURR_CHECK(look(&m.server).glowing == NOT_KEPT);
        PURR_CHECK(tick(&m, ASK_KEEP, true) && ticks(&m, 2) && join(&m, 1, NULL));
        for (int i = 0; i < PLAYERS; i++) PURR_CHECK(look(&m.client[i]).glowing == RUNNING && same_seen(&m.server, &m.client[i]));
        PURR_CHECK(tick(&m, ASK_DOUSE, true));
        for (int i = 0; i < PLAYERS; i++) PURR_CHECK(look(&m.client[i]).glowing == CANCELLED);
        const int value = body_of(&m.server, m.server.Pieces.open).value;
        PURR_CHECK(ticks(&m, 6) && m.repairs[0] == 0 && m.repairs[1] == 0);
        PURR_CHECK(body_of(&m.client[1], m.client[1].Pieces.open).value == value);
        // ...one ended where the players' machines couldn't know it
        PURR_CHECK(tick(&m, ASK_KEEP, true) && ticks(&m, 2) && tick(&m, ASK_DOUSE, false) && ticks(&m, 6));
        for (int i = 0; i < PLAYERS; i++) PURR_CHECK(look(&m.client[i]).glowing == CANCELLED && m.repairs[i] <= 1);
        // ...and one that comes into sight with its object
        PURR_CHECK(tick(&m, ASK_KEEP_BURIED, true) && ticks(&m, 2));
        const uint32_t had = m.repairs[1];
        PURR_CHECK(tick(&m, ASK_DIG, false) && m.repairs[1] == had + 1u);
        PURR_CHECK(m.client[1].purr_tasks_function_Glow.count == 1 && purr_task_handle_equal(
                       body_of(&m.server, m.server.Pieces.buried).glowing, body_of(&m.client[1], m.client[1].Pieces.buried).glowing));
        PURR_CHECK(tick(&m, ASK_DOUSE, true) && ticks(&m, 6) && m.repairs[1] == had + 1u);
        PURR_CHECK(m.client[1].purr_tasks_function_Glow.count == 0);
        end(&m);
    }
}

// ...and one that shows nothing, ended where the players' machines couldn't know it: the one that waits for it there does
// what the server's never does, and not for long
PURR_TEST(visibility_waits_for_one_that_ended_unseen)
{
    for (int whole = 0; whole < 2; whole++) {
        for (int joins = 0; joins < 2; joins++) {
            match m;
            PURR_REQUIRE(begin(&m, whole != 0));
            PURR_CHECK(tick(&m, ASK_QUIET, true) && ticks(&m, 2) && (!joins || join(&m, 1, NULL)));
            PURR_CHECK(tick(&m, ASK_HUSH, false) && m.repairs[0] == 0 && m.repairs[1] == 0);
            PURR_CHECK(ticks(&m, 30));
            for (int i = 0; i < PLAYERS; i++) PURR_CHECK(m.repairs[i] <= 3 && m.client[i].purr_tasks_function_After.count == 0);
            end(&m);
        }
    }
}

// A task that waits for another's end, and what the other gives: joined before, between and after
PURR_TEST(visibility_waits_for_a_kept_task)
{
    for (int at = 0; at < 9; at++) {
        match m;
        PURR_REQUIRE(begin(&m, false));
        PURR_CHECK(tick(&m, ASK_CHAIN, true) && ticks(&m, at) && join(&m, 1, NULL));
        PURR_CHECK(look(&m.client[1]).build == (at < 4 ? RUNNING : COMPLETED));
        PURR_CHECK(ticks(&m, 10) && m.repairs[0] == 0 && m.repairs[1] == 0);
        PURR_CHECK(m.client[1].Tally.built == 42 * 101 && look(&m.client[1]).build == COMPLETED);
        // What it gave is still there to be had, by a wait that starts now
        PURR_CHECK(tick(&m, ASK_FINISH, true) && ticks(&m, 4) && m.repairs[1] == 0);
        PURR_CHECK(m.client[1].Tally.built == 42 * 202);
        end(&m);
    }
    // Started and ended where the players' machines didn't know
    for (int whole = 0; whole < 2; whole++) {
        match m;
        PURR_REQUIRE(begin(&m, whole != 0));
        PURR_CHECK(tick(&m, ASK_CHAIN, false) && ticks(&m, 10));
        for (int i = 0; i < PLAYERS; i++) {
            PURR_CHECK(m.repairs[i] == 1 && m.client[i].Tally.built == 42 * 101 && look(&m.client[i]).build == COMPLETED);
        }
        end(&m);
    }
}

// What a kept task gave goes to those who see what it was worked out from; to the rest its handle reads as cancelled
PURR_TEST(visibility_waits_what_a_task_gave_is_told_as_it_was_worked_out)
{
    match m;
    PURR_REQUIRE(begin(&m, false));
    PURR_CHECK(tick(&m, ASK_RECITE, true) && ticks(&m, 4));
    PURR_CHECK(look(&m.server).note == COMPLETED && look(&m.client[0]).note == COMPLETED);
    PURR_CHECK(join(&m, 0, "HIDDEN-VAULT-WORDS") && join(&m, 1, NULL));
    PURR_CHECK(look(&m.client[0]).note == COMPLETED && look(&m.client[1]).note == CANCELLED && !m.sent_hidden);
    PURR_CHECK(ticks(&m, 3) && look(&m.client[0]).note == COMPLETED && m.repairs[0] == 0);
    end(&m);
}

// Many handles, some let go of and some ended: a machine that joins has the ones that run
PURR_TEST(visibility_waits_of_many_kept_tasks)
{
    match m;
    PURR_REQUIRE(begin(&m, false));
    const uint64_t heap = live_bytes(&m.server);
    PURR_CHECK(tick(&m, ASK_LAMPS, true) && ticks(&m, 1));
    PURR_CHECK(look(&m.server).lamps == 100 && look(&m.client[1]).lamps == 100);
    PURR_CHECK(tick(&m, ASK_SNUFF, true) && join(&m, 1, NULL));
    for (int i = 0; i < PLAYERS; i++) PURR_CHECK(look(&m.client[i]).lamps == 33); // 34 cancelled, 33 let go of
    PURR_CHECK(m.client[1].purr_tasks_function_Flicker.count == 66);
    PURR_CHECK(ticks(&m, 12) && m.repairs[0] == 0 && m.repairs[1] == 0);
    for (int i = 0; i < PLAYERS; i++) PURR_CHECK(look(&m.client[i]).lamps == 0 && m.client[i].purr_tasks_function_Flicker.count == 0);
    // What an entity's handle says is there for as long as the handle is
    PURR_CHECK(tick(&m, ASK_CLEAR, true) && ticks(&m, 6) && m.repairs[0] == 0 && m.repairs[1] == 0);
    PURR_CHECK(live_bytes(&m.server) <= heap + 1024u);
    for (int i = 0; i < PLAYERS; i++) PURR_CHECK(live_bytes(&m.client[i]) <= heap + 1024u);
    // ...and their waits are over with them, where a player is told of both at once
    PURR_CHECK(tick(&m, ASK_LAMPS, true) && ticks(&m, 1) && tick(&m, ASK_CLEAR, false) && ticks(&m, 1));
    for (int i = 0; i < PLAYERS; i++) PURR_CHECK(m.repairs[i] == 1 && m.client[i].purr_tasks_function_Flicker.count == 0);
    end(&m);
}

// Something hidden changes something everyone sees, tick after tick, so each tick of player 1's is repaired. That's nothing
// to the waits of everything else: their machine goes on with every one of them by itself
PURR_TEST(visibility_waits_go_on_while_another_thing_is_repaired)
{
    for (int whole = 0; whole < 2; whole++) {
        match m;
        PURR_REQUIRE(begin(&m, whole));
        PURR_REQUIRE(tick(&m, ASK_LAMPS, true) && tick(&m, ASK_BLINK, true) && ticks(&m, 3));
        const uint32_t before = m.repairs[1];
        uint32_t wrong = 0, most = 0;
        for (int i = 0; i < 40; i++) {
            PURR_REQUIRE(tick(&m, ASK_SHAKE, true));
            wrong += m.behind;
            if (m.behind > most) most = m.behind;
        }
        printf("    %s: %u of 4000 were behind, %u at once\n", whole ? "over the world before" : "over its own run", (unsigned)wrong, (unsigned)most);
        PURR_CHECK(m.repairs[1] - before == 40u && m.repairs[0] == 0u);
        PURR_CHECK(wrong == 0u);
        end(&m);
    }
}

// Player 0's machine goes on with a wait the server can't tell it of, whatever else is put right in every tick. Only where
// that's of what the wait changes is it over there, for the server to say what comes of it: it could be a wrong one
PURR_TEST(visibility_waits_one_untold_goes_on_beside_what_is_put_right)
{
    match m;
    PURR_REQUIRE(begin(&m, false));
    PURR_CHECK(tick(&m, ASK_FRET, true));
    m.stirred = m.server.Pieces.chest;
    for (int i = 0; i < 40; i++) {
        PURR_CHECK(tick(&m, 0, true));
        PURR_CHECK(body_of(&m.own[0], m.server.Pieces.open).value == body_of(&m.server, m.server.Pieces.open).value);
    }
    PURR_CHECK(m.repairs[0] == 40u && m.client[0].purr_tasks_function_Fret.count == 1);
    m.stirred = m.server.Pieces.open;
    PURR_CHECK(ticks(&m, 4) && m.client[0].purr_tasks_function_Fret.count == 0); // (Its row goes in the next tick)
    PURR_CHECK(ticks(&m, 5));
    end(&m);
}

// One the server doesn't have, from what the player's machine guessed wrong, is over within three ticks it did something in
PURR_TEST(visibility_waits_one_only_a_players_machine_has_ends)
{
    static const int asks[] = {ASK_FRET, ASK_BROOD, ASK_GLOW, ASK_ORDER, ASK_DEEP};
    for (uint32_t k = 0; k < sizeof asks / sizeof asks[0]; k++) {
        for (int stirred = 0; stirred < 2; stirred++) {
            match m;
            PURR_REQUIRE(begin(&m, false));
            if (stirred) m.stirred = m.server.Pieces.chest;
            PURR_CHECK(tick_guessed(&m, 0, asks[k]));
            PURR_CHECK(ticks(&m, 8));
            const purr_world *w = &m.client[0];
            PURR_CHECK(!w->purr_tasks_function_Fret.count && !w->purr_tasks_function_Brood.count && !w->purr_tasks_function_Glow.count);
            PURR_CHECK(!w->purr_tasks_function_Step.count && !w->purr_tasks_function_Outer.count);
            PURR_CHECK(m.repairs[0] <= (stirred ? 9u : 4u));
            m.stirred = (purr_entity){0};
            const uint32_t had = m.repairs[0];
            PURR_CHECK(ticks(&m, 8) && m.repairs[0] == had);
            end(&m);
        }
    }
}

// Any of it at any tick, known to the players' machines or not, or something else than they took it for, joined again at
// times: each always has what the server says it has, and nothing piles up
PURR_TEST(visibility_waits_whatever_happens)
{
    for (int whole = 0; whole < 2; whole++) {
        match m;
        PURR_REQUIRE(begin(&m, whole != 0));
        uint32_t dice = 12345u;
        uint64_t least = 0;
        for (int i = 0; i < 1200; i++) {
            dice = dice * 1664525u + 1013904223u;
            const uint32_t r = dice >> 8;
            int ask = r % 3u == 0 ? (int)(r / 3u % (uint32_t)ASK_BURY) + 1 : 0;
            if (ask == ASK_LAMPS && r / 64u % 4u != 0) ask = ASK_SNUFF; // (A hundred entities)
            if (i > 1100) ask = 0;
            static const int wrongly[] = {0, ASK_FRET, ASK_BROOD}; // (Which go on for good)
            const int wrong = i > 1100 ? 0 : wrongly[r / 128u % 3u];
            PURR_REQUIRE(tick_guessed(&m, ask, (r >> 12) % 4u != 0 ? ask : wrong));
            if ((r >> 16) % 50u == 0) PURR_REQUIRE(join(&m, (int)(r >> 15 & 1u), NULL));
            // (The list of steps is all that grows)
            purr_text_use(&m.server.heap, NULL);
            if (i == 1100) least = live_bytes(&m.server);
        }
        PURR_CHECK(live_bytes(&m.server) <= least);
        for (int i = 0; i < PLAYERS; i++) {
            const uint32_t had = m.repairs[i];
            PURR_CHECK(ticks(&m, 5) && m.repairs[i] == had);
            PURR_CHECK(m.client[i].purr_tasks_function_Glow.count == 0 && m.client[i].purr_tasks_function_Step.count == 0);
            PURR_CHECK(m.client[i].purr_tasks_function_Outer.count == 0 && m.client[i].purr_tasks_function_Follow.count == 0);
            PURR_CHECK(m.client[i].purr_tasks_function_Fret.count == 0 && m.client[i].purr_tasks_function_Brood.count == 0);
        }
        PURR_CHECK(!m.sent_hidden);
        end(&m);
    }
}

// Bytes that aren't one are refused, and break nothing
PURR_TEST(visibility_waits_bytes_that_lie_are_refused)
{
    match m;
    PURR_REQUIRE(begin(&m, false));
    PURR_CHECK(tick(&m, ASK_CHAIN, true) && tick(&m, ASK_KEEP, true) && tick(&m, ASK_GUARD, true) && tick(&m, ASK_FOLLOW, true)
               && tick(&m, ASK_DEEP, true) && tick(&m, ASK_DICE, true) && tick(&m, ASK_RECITE, true));
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(&m.server, purr_player_from_index(0), &size);
    PURR_REQUIRE(bytes && size > 8u);
    purr_reader last = {bytes, size, size - 4u, false};
    const uint32_t from = size - 4u - purr_read_u32(&last);
    PURR_REQUIRE(from < size && size - from > 100u);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy);
    int refused = 0;
    for (uint32_t at = from; at < size; at++) {
        static const uint8_t flips[] = {1u, 0x80u, 0xffu, 0x20u};
        for (int k = 0; k < 4; k++) {
            memcpy(copy, bytes, size);
            copy[at] ^= flips[k];
            purr_world lied = {0};
            if (purr_game_api.load_client_state(&lied, copy, size)) {
                for (int i = 0; i < 6; i++) purr_world_tick(&lied); // What it says can be wrong, and its world is a world
            } else refused++;
            purr_world_free(&lied);
        }
    }
    PURR_CHECK(refused > 0);
    for (uint32_t cut = 1; cut < size - from; cut += 3u) {
        purr_world lied = {0};
        PURR_CHECK(!purr_game_api.load_client_state(&lied, bytes, size - cut));
        purr_world_free(&lied);
    }
    free(copy);
    free(bytes);
    end(&m);
}
