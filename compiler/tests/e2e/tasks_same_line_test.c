// What coroutines that one line starts again and again make (tasks_same_line.purr): each thing once, in its tick, with an
// identity of its own, and the same on the server, on a player's machine that ticks beside it and in a tick run again; and that
// a player who is told of a wait isn't told how much it made for others only.
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

enum { LAST = 9 };

typedef struct made { int from, of, tick; } made;

// In the order of `from`, then `of`
static const made WANT[] = {
    {1, 2, 6}, {1, 3, 6},                                             // Started in two ticks, and one tick for both
    {2, 0, 6}, {2, 1, 6},                                             // Two in one tick
    {3, 2, 6}, {3, 3, 6},                                             // Heard in two ticks
    {4, 0, 3}, {4, 1, 4}, {4, 10, 4}, {4, 11, 5}, {4, 20, 5}, {4, 21, 6}, // One awaited after another, by one line
    {5, 0, 4}, {5, 1, 4},                                             // It started and went on in one tick
    {6, 0, 6},
};
enum { COUNT = sizeof(WANT) / sizeof(WANT[0]) };

// Everything made by the end of tick `t`, which has to be what's wanted by then
static void look(const purr_world *w, const int t)
{
    purr_entity all[COUNT];
    int n = 0, want = 0;
    for (int i = 0; i < COUNT; i++) want += WANT[i].tick <= t;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Made(w, e)) continue;
        const Made it = purr_get_Made(w, e);
        int at = 0;
        while (at < COUNT && (WANT[at].from != it.from || WANT[at].of != it.of)) at++;
        PURR_CHECK(at < COUNT && WANT[at].tick <= t && n < COUNT);
        if (n == COUNT) return;
        for (int k = 0; k < n; k++) PURR_CHECK(all[k].lineage != e.lineage);
        all[n++] = e;
    }
    PURR_CHECK(n == want);
}

PURR_TEST(tasks_same_line_make_their_own)
{
    static purr_world world, before, player;
    const purr_player_id sees = purr_player_from_index(0);
    purr_world_init(&world, 0.05f);
    for (int t = 1; t <= LAST; t++) {
        purr_world_copy(&before, &world);
        purr_world_tick(&world);
        look(&world, t);
        purr_world_tick(&before); // Run again
        PURR_CHECK(purr_world_hash(&before) == purr_world_hash(&world));

        uint32_t size = 0;
        uint8_t *bytes = purr_game_api.client_state(&world, sees, &size);
        const uint64_t hash = purr_game_api.client_hash(&world, sees);
        if (t > 1) {
            purr_world_tick(&player);
            PURR_CHECK(purr_game_api.client_hash(&player, sees) == hash);
        }
        // ...and told of all of it now, waits too, it goes on from there
        PURR_CHECK(purr_game_api.load_client_state(&player, bytes, size));
        PURR_CHECK(purr_game_api.client_hash(&player, sees) == hash);
        look(&player, t);
        free(bytes);
    }
    purr_world_free(&world);
    purr_world_free(&before);
    purr_world_free(&player);
}

PURR_TEST(tasks_same_line_tell_nobody)
{
    static purr_world none, some;
    const purr_player_id sees = purr_player_from_index(0);
    purr_world_init(&none, 0.05f);
    purr_world_init(&some, 0.05f);
    for (int t = 1; t <= LAST; t++) {
        purr_world_tick(&none);
        purr_world_tick(&some);
        for (uint32_t i = 0; t == 1 && i < some.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&some.entities, i);
            if (!purr_entity_alive(&some.entities, e) || !purr_has_Den(&some, e)) continue;
            Den den = purr_get_Den(&some, e);
            den.secrets = 3;
            PURR_CHECK(purr_set_Den(&some, e, den));
        }
        if (t > 2) PURR_CHECK(purr_world_hash(&none) != purr_world_hash(&some));
        uint32_t size = 0, size_some = 0;
        uint8_t *bytes = purr_game_api.client_state(&none, sees, &size), *bytes_some = purr_game_api.client_state(&some, sees, &size_some);
        PURR_CHECK(size == size_some && memcmp(bytes, bytes_some, size) == 0);
        PURR_CHECK(purr_game_api.client_hash(&none, sees) == purr_game_api.client_hash(&some, sees));
        look(&some, t);
        free(bytes);
        free(bytes_some);
    }
    purr_world_free(&none);
    purr_world_free(&some);
}
