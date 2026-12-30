// Code that reads and changes what it has just spawned: compiler/tests/e2e/made.purr, a tick at a time. What a run saw of
// it is kept in Rink and Board, and what it made of it is what the entity's row starts with.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/list.h"
#include "purr/text.h"
#include "purr_test.h"
#ifdef PURR_MADE_THREADS
#include "purr/platform.h"
#endif

static bool at(const purr_float3 a, const float x, const float y, const float z)
{
    return a.x == x && a.y == y && a.z == z;
}

static bool says(const purr_text t, const char *want)
{
    const purr_str s = purr_text_view(t);
    return s.bytes == (int32_t)strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

// The scene's entities are there from the start, and Play spawns in the first tick
static void start(purr_world *w)
{
    purr_world_init(w, 0.1f);
    purr_world_tick(w);
}

PURR_TEST(made_is_read_and_changed_by_the_code_that_made_it)
{
    static purr_world w;
    start(&w);
    Rink r = purr_get_Rink(&w, w.Board.rink);
    PURR_REQUIRE(r.step == 1);
    PURR_CHECK(!purr_entity_is_null(r.puck) && purr_entity_is_null(r.bare));
    PURR_CHECK(r.hp == 20 && r.tried == 20 && r.readBack == 120);
    PURR_CHECK(r.hasTag && !r.hasCold && !r.hasRare && r.worth == 6 && !r.triedNamed);
    PURR_CHECK(says(r.name, "puck 1") && r.marks == 20);
    PURR_CHECK(r.kids == 2 && r.kidHp == 70 && r.deepHp == 700 && r.parented && r.under && r.typed);
    PURR_CHECK(at(r.kidFrom, 1, 2, 3) && at(r.kidAt, 5, 2, 3));
    // ...and that is what it was made with
    const Hot hot = purr_get_Hot(&w, r.puck);
    PURR_CHECK(hot.hp == 120 && at(hot.away, 0, 0, 4));
    const Named named = purr_get_Named(&w, r.puck);
    PURR_CHECK(says(named.name, "puck 1"));
    PURR_REQUIRE(purr_list_count(named.marks) == 20);
    for (int32_t i = 0; i < 20; i++) {
        const int32_t *mark = purr_list_read(&w.heap, named.marks, i, sizeof *mark);
        PURR_CHECK(mark && *mark == i);
    }
    PURR_CHECK(at(purr_get_Transform(&w, r.puck).localPosition, 5, 0, 0));
    PURR_REQUIRE(purr_list_count(r.all) == 5);
    for (int32_t i = 0; i < 5; i++) {
        const purr_entity *each = purr_list_read(&w.heap, r.all, i, sizeof *each);
        PURR_CHECK(each && purr_get_Hot(&w, *each).hp == i * 2);
    }
    purr_world_tick(&w); // It is any entity from here on
    r = purr_get_Rink(&w, w.Board.rink);
    PURR_CHECK(r.after == 120 && at(r.at, 5, 0, 0));
    // The heap a world from bytes has is the one its text says: nothing is left in another
    purr_world decoded = {0};
    const uint32_t bytes = purr_world_pack(&w, NULL, 0);
    void *packed = malloc(bytes);
    PURR_REQUIRE(packed != NULL);
    PURR_CHECK(purr_world_pack(&w, packed, bytes) == bytes);
    PURR_REQUIRE(purr_world_unpack(&decoded, packed, bytes));
    free(packed);
    purr_world_tick(&w);
    purr_world_tick(&decoded);
    PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&decoded));
    PURR_CHECK(says(purr_get_Named(&decoded, r.puck).name, "puck 1"));
    purr_world_free(&decoded);
    purr_world_free(&w);
}

PURR_TEST(made_is_under_what_was_there_at_once)
{
    static purr_world w;
    start(&w);
    purr_world_tick(&w);
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (!purr_has_Nest(&w, e)) continue;
        const Nest nest = purr_get_Nest(&w, e);
        PURR_CHECK(nest.step == 2 && nest.count == 41 && nest.named && nest.under);
        PURR_CHECK(nest.beside == ((1 * 7 + 2) * 7 + 3) * 7 + 7 && nest.besideAfter == nest.beside);
        PURR_CHECK(nest.walked != 0 && nest.walkedAfter == nest.walked);
        purr_world_free(&w);
        return;
    }
    PURR_CHECK(false);
}

PURR_TEST(made_is_no_other_runs_until_the_tick_ends)
{
    static purr_world w;
    start(&w);
    PURR_CHECK(w.Board.sharedSeen == 1); // Its own, and nothing of what Share spawned
    PURR_CHECK(purr_get_Hot(&w, w.Board.shared).hp == 1000);
    purr_world_free(&w);
}

PURR_TEST(made_is_what_a_function_is_called_for)
{
    static purr_world w;
    start(&w);
    PURR_CHECK(w.Board.called == 7);
    int there = 0;
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        there += purr_has_Hot(&w, e) && purr_get_Hot(&w, e).hp == 12346;
    }
    PURR_CHECK(there == 1);
    purr_world_free(&w);
}

// What a prefab puts under an entity is made with it: a method finds it by the fields the prefab fills. And a task it
// starts has the entity from its first step on
PURR_TEST(made_with_what_its_fields_name)
{
    static purr_world w;
    start(&w);
    PURR_CHECK(w.Board.squeezed == 36051);
    PURR_CHECK(w.Board.held == 405040);
    Hand hand = purr_get_Hand(&w, w.Board.glove);
    PURR_CHECK(purr_get_Hot(&w, hand.thumb).hp == 36 && hand.held == 5 && hand.first == 5 && hand.ended == 0);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    hand = purr_get_Hand(&w, w.Board.glove);
    PURR_CHECK(hand.ended == 50 && hand.held == 5);
    purr_world_free(&w);
}

PURR_TEST(made_in_a_handler_and_a_task)
{
    static purr_world w;
    start(&w);
    PURR_CHECK(w.Board.heard == 5 && purr_get_Hot(&w, w.Board.heardMade).hp == 5);
    PURR_CHECK(w.Board.task == 21 && purr_get_Hot(&w, w.Board.taskMade).hp == 21);
    PURR_CHECK(w.Board.taskLater == 0);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    PURR_CHECK(w.Board.taskLater == 51);
    purr_world_free(&w);
}

PURR_TEST(made_in_the_local_world)
{
    static purr_world w;
    static purr_local local;
    static purr_views views;
    start(&w);
    purr_local_init(&local);
    for (int frame = 0; frame < 2; frame++) purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Shed.made && local.Shed.uses == 7);
    purr_local_free(&local);
    purr_world_free(&w);
}

// 300 rows, each of which reads back what it spawned: their numbers added up, 0 to 299, in the first tick they are seen
PURR_TEST(made_by_each_row_of_a_system)
{
    static purr_world w;
    start(&w);
    purr_world_tick(&w);
    const int32_t after = w.Board.total;
    purr_world_tick(&w);
    PURR_CHECK(after % 44850 == 0 && w.Board.total == after + 44850);
    purr_world_free(&w);
}

#ifdef PURR_MADE_THREADS
// Lay's rows run apart, each with a queue its thread has: what each finds in it is what one thread's rows do
PURR_TEST(made_on_the_pool_is_one_threads)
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
        for (int i = 0; i < 12; i++) {
            purr_world_copy(&kept, &many);
            purr_world_tick(&one);
            purr_world_tick_on(&many, pool);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        }
        PURR_CHECK(one.Board.total > 0 && one.Board.total == many.Board.total);
        purr_world_free(&kept);
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif
