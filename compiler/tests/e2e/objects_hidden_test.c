#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

enum { PLAYERS = 3, LAST = 24, BACK = 4 };

static purr_player_id player(const int p) { return purr_player_from_index(p); }

static bool contains(const uint8_t *bytes, const uint32_t size, const char *text)
{
    const uint32_t n = (uint32_t)strlen(text);
    for (uint32_t i = 0; i + n <= size; i++) if (memcmp(bytes + i, text, n) == 0) return true;
    return false;
}

// How many objects a tick the rows only the second player has make
static void set_makes(purr_world *w, const int den, const int maker)
{
    int dens = 0, makers = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || purr_has_Open(w, e) || !purr_has_Digs(w, e)) continue;
        const bool digs = purr_has_Den(w, e);
        PURR_CHECK(purr_set_Digs(w, e, (Digs){.makes = digs ? den : maker}));
        *(digs ? &dens : &makers) += 1;
    }
    PURR_CHECK(dens == 1 && makers == 1);
}

typedef struct sent { purr_writer plan, now, was; uint32_t changed; } sent;

// `rows`: what their machine says it has (purr_game.client_rows)
static sent changes(const purr_world *w, const purr_world *before, const int p, const uint64_t rows)
{
    sent s = {.plan = {.grows = true}, .now = {.grows = true}, .was = {.grows = true}};
    PURR_CHECK(purr_game_api.client_changes(w, before, w, player(p), rows, NULL, NULL, &s.plan, &s.now, &s.was, &s.changed, NULL));
    return s;
}

static void sent_free(sent *s) { free(s->plan.data); free(s->now.data); free(s->was.data); }

static bool same_bytes(const purr_writer *a, const purr_writer *b)
{
    return a->size == b->size && (!a->size || memcmp(a->data, b->data, a->size) == 0);
}

// Two matches that differ in how many objects their hidden rows make: a player who may not see those is sent the same
// of both, byte for byte, whole and as changes
PURR_TEST(nothing_tells)
{
    purr_world few = {0}, many = {0}, few_was[BACK] = {0}, many_was[BACK] = {0};
    purr_world_init(&few, 0.05f);
    purr_world_init(&many, 0.05f);
    for (int t = 1; t <= LAST; t++) {
        purr_world_copy(&few_was[t % BACK], &few);
        purr_world_copy(&many_was[t % BACK], &many);
        if (t > 1) set_makes(&few, 0, 0), set_makes(&many, t % 4 * 3, t % 3);
        purr_world_tick(&few);
        purr_world_tick(&many);
        for (int p = 0; p < PLAYERS; p++) {
            const bool sees = p == 1;
            uint32_t size = 0, size_many = 0;
            uint8_t *bytes = purr_game_api.client_state(&few, player(p), &size), *bytes_many = purr_game_api.client_state(&many, player(p), &size_many);
            const bool same = size == size_many && memcmp(bytes, bytes_many, size) == 0;
            if (t > 2) PURR_CHECK(same == !sees);
            PURR_CHECK((purr_game_api.client_hash(&few, player(p)) == purr_game_api.client_hash(&many, player(p))) == same);
            free(bytes);
            free(bytes_many);
            for (int back = 1; back <= BACK && back < t; back++) {
                const uint64_t rows = purr_game_api.client_rows(&few_was[(t - back + 1) % BACK]);
                sent a = changes(&few, &few_was[(t - back + 1) % BACK], p, rows), b = changes(&many, &many_was[(t - back + 1) % BACK], p, rows);
                const bool alike = same_bytes(&a.plan, &b.plan) && same_bytes(&a.now, &b.now) && same_bytes(&a.was, &b.was) && a.changed == b.changed;
                if (!sees) PURR_CHECK(alike);
                sent_free(&a);
                sent_free(&b);
            }
        }
    }
    purr_world_free(&few);
    purr_world_free(&many);
    for (int i = 0; i < BACK; i++) purr_world_free(&few_was[i]), purr_world_free(&many_was[i]);
}

// Which players may have the object of this name after the tick whose Time.tick is `t`, a bit each
static unsigned may_have(const char *name, const int t)
{
    enum { ALL = 7, FIRST = 1, SECOND = 2 };
    if (!strcmp(name, "open-one")) return t < 5 ? ALL : t < 6 ? FIRST : 0;
    if (!strcmp(name, "pocket-six")) return t >= 6 ? FIRST : 0;
    if (!strcmp(name, "open-new")) return t >= 5 && t < 9 ? ALL : 0;
    if (!strcmp(name, "changed-by-den")) return t >= 9 ? ALL : 0;
    if (!strcmp(name, "reached")) return t >= 10 && t < 12 ? ALL : 0;
    if (!strcmp(name, "shown-a-while")) return t < 14 ? 0 : t < 16 ? ALL : t < 17 ? SECOND : 0;
    if (!strcmp(name, "hidden-again")) return t >= 17 ? SECOND : 0;
    if (!strcmp(name, "den-too")) return t >= 1 ? SECOND : 0;
    return 0;
}

// An object only a hidden place has is in nothing a player is sent, and one that a place they may see has is
PURR_TEST(who_has_it)
{
    static const char *const names[] = {"open-one", "pocket-six", "open-new", "changed-by-den", "reached", "shown-a-while", "hidden-again", "den-too"};
    purr_world w = {0}, was = {0};
    purr_world_init(&w, 0.05f);
    for (int t = 1; t <= LAST; t++) {
        purr_world_copy(&was, &w);
        if (t > 1) set_makes(&w, 1, 0);
        purr_world_tick(&w);
        for (int p = 0; p < PLAYERS; p++) {
            uint32_t size = 0;
            uint8_t *bytes = purr_game_api.client_state(&w, player(p), &size);
            sent s = changes(&w, &was, p, purr_game_api.client_rows(&was));
            for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
                const bool may = may_have(names[i], t - 1) >> p & 1u, had = may_have(names[i], t - 2) >> p & 1u;
                PURR_CHECK(contains(bytes, size, names[i]) == may);
                if (!may) PURR_CHECK(!contains(s.plan.data, s.plan.size, names[i]) && !contains(s.now.data, s.now.size, names[i]));
                if (!may && !had) PURR_CHECK(!contains(s.was.data, s.was.size, names[i]));
                if (may && !had) PURR_CHECK(contains(s.now.data, s.now.size, names[i]));
            }
            free(bytes);
            sent_free(&s);
        }
    }
    purr_world_free(&w);
    purr_world_free(&was);
}

static uint32_t dice;
static uint32_t roll(const uint32_t n) { dice = dice * 1664525u + 1013904223u; return (dice >> 8) % n; }

static void joins(purr_world *to, const purr_world *server, const int p)
{
    uint32_t size = 0, again = 0;
    uint8_t *bytes = purr_game_api.client_state(server, player(p), &size);
    PURR_CHECK(bytes && purr_game_api.load_client_state(to, bytes, size));
    uint8_t *mine = purr_game_api.client_state(to, player(p), &again);
    PURR_CHECK(again == size && memcmp(mine, bytes, size) == 0);
    PURR_CHECK(purr_game_api.client_hash(to, player(p)) == purr_game_api.client_hash(server, player(p)));
    free(mine);
    free(bytes);
}

// The server's changes for player `p`, against what their machine worked out itself (`own`, from `last`) or against `last`
static void repairs(purr_world *client, purr_world *own, const purr_world *server, const purr_world *last, const int p, const bool whole)
{
    purr_client_sums sums = {.count = PURR_CLIENT_GROUPS_MOST};
    uint8_t apart[PURR_CLIENT_GROUPS_MOST / 8u] = {0};
    PURR_CHECK(purr_game_api.client_changes_sums(own, client, player(p), &sums));
    sent s = {.plan = {.grows = true}, .now = {.grows = true}, .was = {.grows = true}};
    uint32_t was_size = 0;
    PURR_CHECK(purr_game_api.client_changes(server, last, server, player(p), purr_game_api.client_rows(client), whole ? NULL : &sums, whole ? NULL : apart, &s.plan, &s.now, &s.was, &s.changed, NULL));
    uint8_t *mine = purr_game_api.client_changes_base(client, player(p), s.plan.data, s.plan.size, &was_size, NULL);
    PURR_CHECK(mine && was_size == s.was.size && (!was_size || memcmp(mine, s.was.data, was_size) == 0));
    free(mine);
    if (!whole) {
        PURR_CHECK(purr_game_api.client_changes_back(own, client, player(p), apart, sums.count));
        purr_world_copy(client, own);
    }
    PURR_CHECK(purr_game_api.apply_client_changes(client, s.plan.data, s.plan.size, s.now.data, s.now.size, s.was.data, s.was.size));
    PURR_CHECK(purr_game_api.client_hash(client, player(p)) == purr_game_api.client_hash(server, player(p)));
    sent_free(&s);
}

// Each player's machine runs the match beside the server, and at times leaves a tick out: what they're sent sets them right,
// and a tick left out of nothing they can't see leaves them right by themselves
static void test_played(const uint32_t seed)
{
    purr_world server = {0}, last = {0}, client[PLAYERS] = {0}, own[PLAYERS] = {0}, joined = {0};
    int right = 0, repaired = 0;
    dice = seed;
    purr_world_init(&server, 0.05f);
    purr_world_tick(&server);
    for (int p = 0; p < PLAYERS; p++) joins(&client[p], &server, p);
    for (int t = 0; t < 40; t++) {
        purr_world_copy(&last, &server);
        for (int p = 0; p < PLAYERS; p++) purr_world_copy(&own[p], &client[p]);
        const int run = 1 + (int)roll(3u);
        const uint32_t misses = roll(4u);
        set_makes(&server, (int)roll(4u), (int)roll(3u));
        for (int k = 0; k < run; k++) {
            purr_player_id ids[PLAYERS];
            uint64_t hashes[PLAYERS];
            purr_world_tick(&server);
            for (int p = 0; p < PLAYERS; p++) ids[p] = player(p);
            purr_game_api.client_hashes(&server, ids, PLAYERS, hashes, NULL);
            for (int p = 0; p < PLAYERS; p++) {
                PURR_CHECK(hashes[p] == purr_game_api.client_hash(&server, player(p)));
                if (roll(4u) >= misses) purr_world_tick(&own[p]);
            }
        }
        for (int p = 0; p < PLAYERS; p++) {
            if (purr_game_api.client_hash(&own[p], player(p)) == purr_game_api.client_hash(&server, player(p))) {
                purr_world_copy(&client[p], &own[p]);
                right++;
            } else {
                repairs(&client[p], &own[p], &server, &last, p, roll(3u) == 0u);
                repaired++;
            }
        }
        if (roll(8u) == 0u) joins(&joined, &server, (int)roll(PLAYERS));
    }
    PURR_CHECK(right > 20 && repaired > 20);
    purr_world_free(&server);
    purr_world_free(&last);
    purr_world_free(&joined);
    for (int p = 0; p < PLAYERS; p++) purr_world_free(&client[p]), purr_world_free(&own[p]);
}

PURR_TEST(played)
{
    for (uint32_t seed = 1; seed <= 6; seed++) test_played(seed);
}

// A pool that's one thread saying it has eight: the second takes every task there is, and then the caller
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    purr_store *const stores = purr_active_stores;
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];
    purr_stores_use(NULL); // What another thread has before it's handed anything
    purr_text_use(NULL, NULL);
    const purr_jobs *const were = purr_loops_enter(NULL);
    work(context, 1);
    purr_loops_leave(were);
    purr_stores_use(stores);
    purr_text_use(match, local);
    work(context, 0);
}

// An object is the same one to every machine whichever thread made it
PURR_TEST(made_on_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world one = {0}, many = {0};
    purr_world_init(&one, 0.05f);
    purr_world_init(&many, 0.05f);
    for (int t = 1; t <= LAST; t++) {
        purr_world_tick(&one);
        purr_world_tick_on(&many, &fake);
        if (t == 1) set_makes(&one, 3, 2), set_makes(&many, 3, 2);
        for (int p = 0; p < PLAYERS; p++) PURR_CHECK(purr_game_api.client_hash(&one, player(p)) == purr_game_api.client_hash(&many, player(p)));
    }
    purr_world_free(&one);
    purr_world_free(&many);
}
