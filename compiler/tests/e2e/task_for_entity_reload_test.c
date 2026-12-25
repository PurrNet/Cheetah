// A hot reload with tasks of other entities waiting in the match (task_for_entity.purr, built with its layout).
// A task started with the component an Edit changes
// has a row like any other, with the edited entity for its owner, so a reload carries it by its bytes and it goes
// on for that entity; and where its function's code is another build's, it is dropped, counted and named with its
// function's others, and the edited entity's count of tasks falls with it. As async_world_reload_test.c does for
// tasks of the entity that started them.

#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/migrate.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

enum { TICKS = 9 };

static purr_entity strikers[10];

static void find(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Striker(w, e)) strikers[purr_get_Striker(w, e).id] = e;
    }
}

// The tasks waiting in a world, of every function
static uint32_t waiting(const purr_world *w)
{
    return w->purr_tasks_function_Wound.count + w->purr_tasks_function_Watch.count + w->purr_tasks_function_Later.count
         + w->purr_tasks_function_Brand.count;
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

// Carried at every tick of the game's run: after the strikes of tick 2 (three ticks run) ten tasks wait, nine of
// them started with an Edit's component, eight for an entity other than the one whose code started them. The
// world carried goes on tick by tick as the one it was carried from
PURR_TEST(a_reload_carries_the_waiting_tasks_of_edited_entities)
{
    static purr_world host, reloaded;
    for (int at = 1; at < TICKS - 1; at++) {
        purr_world_init(&host, 1.0f / 30.0f);
        for (int i = 0; i < at; i++) purr_world_tick(&host);
        const uint32_t tasks = waiting(&host);
        if (at == 3) PURR_CHECK(tasks == 10u && host.purr_tasks_function_Wound.count == 7u);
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
        PURR_CHECK(host.Board.flashes == 100011101 && host.Board.watched == 55);
        PURR_CHECK(reloaded.Board.flashes == 100011101 && reloaded.Board.watched == 55);
        PURR_CHECK(waiting(&reloaded) == 0);
        purr_world_free(&reloaded);
        purr_world_free(&host);
    }
}

// The same world from a build where Wound was other code. Its seven waiting tasks are dropped, and the reload says
// how many and whose function's, as for any task: nothing in what it says is of an owner. The targets they were
// started for have no task any more, where the target whose task is a Watch still has its one
PURR_TEST(a_reload_drops_the_tasks_of_edited_entities_with_their_functions_others)
{
    static purr_world host, reloaded;
    const purr_layout *l = &purr_game_layout;
    purr_layout_tasks *tables = malloc(l->match.task_count * sizeof *tables);
    PURR_REQUIRE(tables != NULL);
    int renamed = 0;
    for (uint32_t i = 0; i < l->match.task_count; i++) {
        tables[i] = l->match.tasks[i];
        if (strncmp(tables[i].name, "Wound ", 6) != 0) continue;
        tables[i].name = "Wound 0000000000000000";
        renamed++;
    }
    PURR_REQUIRE(renamed == 1);
    purr_layout old = *l;
    old.match.tasks = tables;

    purr_world_init(&host, 1.0f / 30.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&host); // Through tick 2, where every striker strikes
    find(&host);
    PURR_REQUIRE(host.purr_tasks_function_Wound.count == 7u && waiting(&host) == 10u);
    purr_migration m;
    PURR_REQUIRE(carry(&old, &host, &reloaded, &m));
    PURR_CHECK(m.tasks_dropped == 7u && m.entities_dropped == 0);
    PURR_CHECK(strcmp(m.tasks_named, "Wound") == 0);
    PURR_CHECK(reloaded.purr_tasks_function_Wound.count == 0 && waiting(&reloaded) == 3u);
    PURR_CHECK(reloaded.purr_task_order == host.purr_task_order); // The order goes on all the same

    purr_world_tick(&host); // Tick 3: each striker counts its target's tasks
    purr_world_tick(&reloaded);
    PURR_CHECK(purr_get_Striker(&host, strikers[1]).theirs == 1 && purr_get_Striker(&reloaded, strikers[1]).theirs == 0);
    PURR_CHECK(purr_get_Striker(&host, strikers[4]).theirs == 1 && purr_get_Striker(&reloaded, strikers[4]).theirs == 0);
    PURR_CHECK(purr_get_Striker(&host, strikers[8]).theirs == 1 && purr_get_Striker(&reloaded, strikers[8]).theirs == 1);
    PURR_CHECK(host.Board.watched == 55 && reloaded.Board.watched == 55); // The Watch went on in both

    // The dropped never go on: no flash of tick 2's Wounds in the world carried over. The one the new build has
    // started since, for striker 5's target as tick 3 ended, runs to its end
    purr_world_tick(&host);
    purr_world_tick(&reloaded);
    PURR_CHECK(host.Board.flashes == 100001101 && reloaded.Board.flashes == 0);
    PURR_CHECK(reloaded.purr_tasks_function_Wound.count == 1u);
    purr_world_tick(&host);
    purr_world_tick(&reloaded);
    PURR_CHECK(host.Board.flashes == 100011101 && reloaded.Board.flashes == 10000);
    PURR_CHECK(waiting(&reloaded) == 0);
    purr_world_free(&reloaded);
    purr_world_free(&host);
    free(tables);
}
