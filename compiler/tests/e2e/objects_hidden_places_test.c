// Two matches that differ in how many objects a hidden row makes are the same to a player who may not see it, whatever those
// were made in the middle of: of objects_hidden_places.purr, and of the random programs of objects_hidden_random.mjs.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

enum { PLAYERS = 3, SEES = 1, LAST = 9, BACK = 3 };

static purr_player_id player(const int p) { return purr_player_from_index(p); }

// How many objects a hidden maker makes each time from now on; and how many the hidden entity has kept
static int set_makes(purr_world *w, const int makes)
{
    int kept = -1;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Den(w, e)) continue;
        PURR_CHECK(kept < 0 && purr_set_Digs(w, e, (Digs){.makes = makes}));
        kept = purr_get_Den(w, e).n;
    }
    return kept;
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

PURR_TEST(nothing_tells)
{
    static purr_world few, many, few_was[BACK], many_was[BACK], own[PLAYERS];
    int kept = 0;
    purr_world_init(&few, 0.05f);
    purr_world_init(&many, 0.05f);
    for (int t = 1; t <= LAST; t++) {
        purr_world_copy(&few_was[t % BACK], &few);
        purr_world_copy(&many_was[t % BACK], &many);
        if (t > 1) {
            PURR_CHECK(set_makes(&few, 0) == 0);
            kept += set_makes(&many, 1 + t % 3);
        }
        purr_world_tick(&few);
        purr_world_tick(&many);
        for (int p = 0; p < PLAYERS; p++) {
            if (p == SEES) continue;
            uint32_t size = 0, size_many = 0;
            uint8_t *bytes = purr_game_api.client_state(&few, player(p), &size), *bytes_many = purr_game_api.client_state(&many, player(p), &size_many);
            const bool same = size == size_many && memcmp(bytes, bytes_many, size) == 0;
            if (!same) {
                uint32_t at = 0;
                while (at < size && at < size_many && bytes[at] == bytes_many[at]) at++;
                fprintf(stderr, "player %d is told of hidden objects after tick %d: %u bytes, and %u with them, which differ from byte %u on\n", p, t, size, size_many, at);
            }
            PURR_CHECK(same);
            PURR_CHECK(purr_game_api.client_hash(&few, player(p)) == purr_game_api.client_hash(&many, player(p)));
            // Their own machine has none of what's hidden, and works out the same match
            if (t == 1) PURR_CHECK(purr_game_api.load_client_state(&own[p], bytes, size));
            else purr_world_tick(&own[p]);
            PURR_CHECK(purr_game_api.client_hash(&own[p], player(p)) == purr_game_api.client_hash(&few, player(p)));
            free(bytes);
            free(bytes_many);
            for (int back = 1; back <= BACK && back < t; back++) {
                const uint64_t rows = purr_game_api.client_rows(&own[p]);
                sent a = changes(&few, &few_was[(t - back + 1) % BACK], p, rows), b = changes(&many, &many_was[(t - back + 1) % BACK], p, rows);
                PURR_CHECK(same_bytes(&a.plan, &b.plan) && same_bytes(&a.now, &b.now) && same_bytes(&a.was, &b.was) && a.changed == b.changed);
                sent_free(&a);
                sent_free(&b);
            }
        }
    }
    PURR_CHECK(kept > 0);
    purr_world_free(&few);
    purr_world_free(&many);
    for (int i = 0; i < BACK; i++) purr_world_free(&few_was[i]), purr_world_free(&many_was[i]);
    for (int p = 0; p < PLAYERS; p++) if (p != SEES) purr_world_free(&own[p]);
}
