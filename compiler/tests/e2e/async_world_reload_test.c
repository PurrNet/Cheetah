// A hot reload with tasks that take the World waiting in the match (async_world.purr, built with its layout).
// A reload carries a world over by its
// bytes (purr_migrate_world), and a waiting task with it where its function's code and its frame are the new
// build's too: a table of tasks is named by a fingerprint of both. Here the world is carried at every tick of the
// game's run, with tasks of every function waiting in it (those that hold an Entity<Enemy> and a plain Entity
// across their waits, one that awaits another, one that loops over a query, those a task started), and goes on tick
// by tick as the world it was carried from. And carried from a build where one function's code was another's: that
// function's tasks are dropped, counted and named, every other task goes on, and the tasks the new build starts of
// the function afterwards run to their end. And from a build where every function's was: no task is left, and what
// the reload names is as many functions as fit, with a mark that there are more.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/migrate.h"
#include "purr/text.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

enum { TICKS = 14 };

// The tasks waiting in a world, of every function
static uint32_t waiting(const purr_world *w)
{
    return w->purr_tasks_function_Smolder.count + w->purr_tasks_function_Scorch.count + w->purr_tasks_function_Stalk.count
         + w->purr_tasks_function_Sound.count + w->purr_tasks_function_Sweep.count + w->purr_tasks_function_Hatch.count;
}

// How many tasks of each kind came to their end (what each said as it ended: 1000 for each kind after Smolder)
static void ended(purr_world *w, int32_t kinds[6])
{
    memset(kinds, 0, 6 * sizeof kinds[0]);
    purr_text_use(&w->heap, NULL); // A list's count is read from the heap in use, which is the world's that ticked last
    for (int32_t i = 0; i < purr_list_count(w->Board.order); i++) {
        const int32_t by = *(const int32_t *)purr_list_read(&w->heap, w->Board.order, (uint32_t)i, sizeof(int32_t));
        if (by >= 0 && by < 6000) kinds[by / 1000]++;
    }
}

// `from` carried over to `to` as a reload carries it, from a build whose layout is `old`: what that did is in `m`
static bool carry(const purr_layout *old, const purr_world *from, purr_world *to, purr_migration *m)
{
    *m = (purr_migration){0};
    const uint32_t size = purr_world_pack(from, NULL, 0);
    uint8_t *bytes = malloc(size);
    void *carried = NULL;
    uint32_t carried_size = 0;
    bool ok = bytes != NULL && purr_world_pack(from, bytes, size) == size;
    ok = ok && purr_migrate_world(old, &old->match, bytes, size, &purr_game_layout, &purr_game_layout.match, &carried,
                                  &carried_size, m);
    ok = ok && purr_world_unpack(to, carried, carried_size);
    free(carried);
    free(bytes);
    return ok;
}

PURR_TEST(async_world_reload_carries_waiting_tasks_that_take_the_world)
{
    static purr_world host, reloaded;
    uint32_t most = 0;
    for (int at = 1; at < TICKS - 1; at++) {
        purr_world_init(&host, 1.0f);
        for (int i = 0; i < at; i++) purr_world_tick(&host);
        const uint32_t tasks = waiting(&host);
        if (tasks > most) most = tasks;
        purr_migration m;
        PURR_REQUIRE(carry(&purr_game_layout, &host, &reloaded, &m));
        PURR_CHECK(m.tasks_dropped == 0 && m.entities_dropped == 0);
        PURR_CHECK(waiting(&reloaded) == tasks);
        PURR_CHECK(reloaded.purr_task_order == host.purr_task_order);
        PURR_CHECK(purr_world_hash(&reloaded) == purr_world_hash(&host));
        for (int i = at; i < TICKS; i++) {
            purr_world_tick(&host);
            purr_world_tick(&reloaded);
            PURR_CHECK(purr_world_hash(&reloaded) == purr_world_hash(&host));
        }
        int32_t a[6], b[6];
        ended(&host, a);
        ended(&reloaded, b);
        PURR_CHECK(memcmp(a, b, sizeof a) == 0);
        PURR_CHECK(a[0] > 0 && a[1] > 0 && a[2] > 0 && a[3] > 0 && a[4] > 0 && a[5] > 0); // Every kind ran to its end
        purr_world_free(&reloaded);
        purr_world_free(&host);
    }
    PURR_CHECK(most >= 8u); // Tasks were in what was carried
}

// The same world from a build where Stalk was other code (its table has another name: the fingerprint of its code
// and frame). Its waiting tasks are dropped, and the reload says how many and whose; nothing else is
PURR_TEST(async_world_reload_drops_the_tasks_of_a_function_whose_code_changed)
{
    static purr_world host, reloaded;
    const purr_layout *l = &purr_game_layout;
    purr_layout_tasks *tables = malloc(l->match.task_count * sizeof *tables);
    PURR_REQUIRE(tables != NULL);
    int renamed = 0;
    for (uint32_t i = 0; i < l->match.task_count; i++) {
        tables[i] = l->match.tasks[i];
        if (strncmp(tables[i].name, "Stalk ", 6) != 0) continue;
        tables[i].name = "Stalk 0000000000000000";
        renamed++;
    }
    PURR_REQUIRE(renamed == 1);
    purr_layout old = *l;
    old.match.tasks = tables;

    enum { AT = 6, AFTER = 5 }; // A Stalk ends five ticks after the one it started in
    purr_world_init(&host, 1.0f);
    for (int i = 0; i < AT; i++) purr_world_tick(&host);
    const uint32_t stalking = host.purr_tasks_function_Stalk.count, others = waiting(&host) - stalking;
    PURR_REQUIRE(stalking > 0 && others > 0);
    int32_t before[6];
    ended(&host, before);
    purr_migration m;
    PURR_REQUIRE(carry(&old, &host, &reloaded, &m));
    PURR_CHECK(m.tasks_dropped == stalking && m.entities_dropped == 0);
    PURR_CHECK(strcmp(m.tasks_named, "Stalk") == 0);
    PURR_CHECK(reloaded.purr_tasks_function_Stalk.count == 0 && waiting(&reloaded) == others);
    PURR_CHECK(reloaded.purr_task_order == host.purr_task_order); // The order goes on all the same

    // The tasks that were dropped never go on: for as long as one started before the reload would have taken, no
    // Stalk ends in the world carried over, where they end in the world left alone. Every other task ends as there
    for (int i = 0; i < AFTER; i++) {
        purr_world_tick(&host);
        purr_world_tick(&reloaded);
    }
    int32_t a[6], b[6];
    ended(&host, a);
    ended(&reloaded, b);
    PURR_CHECK(a[2] > before[2] && b[2] == before[2]);
    PURR_CHECK(a[0] == b[0] && a[1] == b[1] && a[3] == b[3] && a[4] == b[4] && a[5] == b[5]);
    PURR_CHECK(a[0] > before[0] && a[1] > before[1]);
    // ...and those the new build started of it since run to their end
    PURR_CHECK(reloaded.purr_tasks_function_Stalk.count > 0);
    for (int i = 0; i < AFTER; i++) purr_world_tick(&reloaded);
    ended(&reloaded, b);
    PURR_CHECK(b[2] > before[2]);
    purr_world_free(&reloaded);
    purr_world_free(&host);
    free(tables);
}

// ...and from a build none of whose async functions is this one's: every waiting task is dropped, and the names the
// reload gives are those that fit in what it keeps for them, with "..." for the rest
PURR_TEST(async_world_reload_names_as_many_dropped_functions_as_fit)
{
    static purr_world host, reloaded;
    static char names[16][64];
    const purr_layout *l = &purr_game_layout;
    PURR_REQUIRE(l->match.task_count >= 6u && l->match.task_count <= 16u);
    purr_layout_tasks *tables = malloc(l->match.task_count * sizeof *tables);
    PURR_REQUIRE(tables != NULL);
    for (uint32_t i = 0; i < l->match.task_count; i++) {
        tables[i] = l->match.tasks[i];
        snprintf(names[i], sizeof names[i], "A_function_of_the_last_build_%u 0000000000000000", (unsigned)i);
        tables[i].name = names[i];
    }
    purr_layout old = *l;
    old.match.tasks = tables;
    purr_world_init(&host, 1.0f);
    for (int i = 0; i < 6; i++) purr_world_tick(&host);
    uint32_t kinds = 0; // Functions with a task waiting
    kinds += host.purr_tasks_function_Smolder.count > 0;
    kinds += host.purr_tasks_function_Scorch.count > 0;
    kinds += host.purr_tasks_function_Stalk.count > 0;
    kinds += host.purr_tasks_function_Sound.count > 0;
    kinds += host.purr_tasks_function_Sweep.count > 0;
    PURR_REQUIRE(kinds == 5u);
    purr_migration m;
    PURR_REQUIRE(carry(&old, &host, &reloaded, &m));
    PURR_CHECK(m.tasks_dropped >= waiting(&host) && waiting(&reloaded) == 0);
    // Each name is 30 letters and there is room for 95: two, and the mark
    const size_t length = strlen(m.tasks_named);
    PURR_CHECK(length < sizeof m.tasks_named && length > 5u && strcmp(m.tasks_named + length - 5u, ", ...") == 0);
    PURR_CHECK(strncmp(m.tasks_named, "A_function_of_the_last_build_", 29) == 0);
    PURR_CHECK(strstr(m.tasks_named, "0000") == NULL); // The fingerprint is no part of a name
    uint32_t named = 0;
    for (const char *p = m.tasks_named; (p = strstr(p, "A_function")) != NULL; p++) named++;
    PURR_CHECK(named == 2u);
    for (int i = 0; i < 8; i++) purr_world_tick(&reloaded);
    PURR_CHECK(waiting(&reloaded) > 0); // The new build's own, started since
    purr_world_free(&reloaded);
    purr_world_free(&host);
    free(tables);
}
