// Code that reads and changes a component it has just added: compiler/tests/e2e/added.purr, a tick at a time. The game
// checks what its runs see, and keeps the numbers of the checks that didn't hold in Board.failed.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/list.h"
#include "purr/text.h"
#include "purr_test.h"
#ifdef PURR_ADDED_THREADS
#include "purr/platform.h"
#endif

static bool says(const purr_text t, const char *want)
{
    const purr_str s = purr_text_view(t);
    return s.bytes == (int32_t)strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

// How many of the game's checks held, or -1 with those that didn't printed
static int held(const purr_world *w)
{
    const int32_t failed = purr_list_count(w->Board.failed);
    for (int32_t i = 0; i < failed; i++) {
        const int32_t *number = purr_list_read(&w->heap, w->Board.failed, i, sizeof *number);
        printf("    check %d of added.purr didn't hold\n", number ? *number : 0);
    }
    return failed ? -1 : w->Board.checks;
}

PURR_TEST(added_is_read_and_changed_by_the_code_that_added_it)
{
    static purr_world w;
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    PURR_CHECK(held(&w) == 59);
    // What the code saw last is what the entity has, and nothing it took away again
    const purr_entity on[] = {w.Board.a, w.Board.b, w.Board.made};
    for (int i = 0; i < 3; i++) {
        PURR_REQUIRE(purr_has_Shield(&w, on[i]));
        const Shield s = purr_get_Shield(&w, on[i]);
        PURR_CHECK(s.power == 60 && s.boosts == 0 && says(s.name, "arm 60") && purr_list_count(s.hits) == 0);
        PURR_CHECK(purr_get_Rare(&w, on[i]).worth == 42 && !purr_has_Mark(&w, on[i]));
        PURR_CHECK(purr_get_Weight(&w, on[i]).kilos == 1);
    }
    PURR_CHECK(w.Board.heard == 33 && purr_get_Plain(&w, w.Board.a).n == 33);
    purr_world_tick(&w);
    PURR_CHECK(held(&w) > 0);
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Board.dead));
    PURR_CHECK(purr_get_Shield(&w, w.Board.a).power == 60 && purr_get_Plain(&w, w.Board.a).n == 71);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(w.Board.step == 6 && held(&w) > 0);
    purr_world_free(&w);
}

PURR_TEST(added_is_no_other_runs_until_the_tick_ends)
{
    static purr_world w;
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    PURR_CHECK(w.Board.step == 1 && w.Board.othersSaw == 0);
    purr_world_free(&w);
}

// 300 rows, each of which reads back what it gave itself, and none another's: their numbers and one, added up
PURR_TEST(added_by_each_row_of_a_system)
{
    static purr_world w;
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    PURR_CHECK(w.Board.total == 44850 + 300);
    PURR_CHECK(w.Board.many == 0); // (No row has one until the tick ends)
    purr_world_tick(&w);
    PURR_CHECK(w.Board.total == 2 * 44850 + 3 * 300);
    purr_world_free(&w);
}

PURR_TEST(added_in_a_task)
{
    static purr_world w;
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    Runner r = purr_get_Runner(&w, w.Board.runner);
    PURR_CHECK(r.seen == 6 && r.later == 0 && r.started == 7);
    PURR_CHECK(purr_get_Kid(&w, w.Board.runner).n == 6 && purr_get_Size(&w, w.Board.runner).of == 7);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    r = purr_get_Runner(&w, w.Board.runner);
    PURR_CHECK(r.later == 6 && r.last == 58);
    PURR_CHECK(purr_get_Kid(&w, w.Board.runner).n == 50 && purr_get_Kid(&w, r.made).n == 8);
    // The task's first step and the Edit that started it changed the one added, and another system the row's, as it was
    PURR_CHECK(r.held == 616 && r.row == 7);
    for (int i = 0; i < 2; i++) purr_world_tick(&w);
    PURR_CHECK(purr_get_Size(&w, w.Board.runner).of == 1600);
    purr_world_free(&w);
}

PURR_TEST(added_in_the_local_world)
{
    static purr_world w;
    static purr_local local;
    static purr_views views;
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    purr_local_init(&local);
    for (int frame = 0; frame < 2; frame++) purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Shed.made && local.Shed.had && local.Shed.uses == 7 && local.Shed.gone);
    PURR_CHECK(!purr_has_purr_local_component_Handle(&local, local.Shed.tool));
    purr_local_free(&local);
    purr_world_free(&w);
}

// A rollback goes back to a tick and runs it again: the same, from a copy and from a world made of its bytes
PURR_TEST(added_is_the_same_run_again)
{
    static purr_world w, again;
    purr_world decoded = {0};
    purr_world_init(&w, 0.1f);
    purr_world_init(&again, 0.1f);
    for (int i = 0; i < 6; i++) {
        purr_world_copy(&again, &w);
        const uint32_t bytes = purr_world_pack(&w, NULL, 0);
        void *packed = malloc(bytes);
        PURR_REQUIRE(packed != NULL);
        PURR_CHECK(purr_world_pack(&w, packed, bytes) == bytes);
        PURR_REQUIRE(purr_world_unpack(&decoded, packed, bytes));
        free(packed);
        purr_world_tick(&w);
        purr_world_tick(&again);
        purr_world_tick(&decoded);
        PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&again) && purr_world_hash(&w) == purr_world_hash(&decoded));
    }
    PURR_CHECK(held(&again) > 0 && held(&decoded) > 0);
    purr_world_free(&decoded);
    purr_world_free(&again);
    purr_world_free(&w);
}

#ifdef PURR_ADDED_THREADS
// Own's rows run apart, each with a queue its thread has: what each finds in it is what one thread's rows do
PURR_TEST(added_on_the_pool_is_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world one, many, kept;
    for (int attempt = 0; attempt < 4; attempt++) {
        purr_world_init(&one, 0.1f);
        purr_world_init(&many, 0.1f);
        for (int i = 0; i < 8; i++) {
            purr_world_copy(&kept, &many);
            purr_world_tick(&one);
            purr_world_tick_on(&many, pool);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        }
        PURR_CHECK(held(&many) > 0 && one.Board.total == many.Board.total);
        purr_world_free(&kept);
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif
