// The `machine` and `tree` statements (machines_and_trees.purr). What each tick does is worked out by hand.

#include "game.h"
#include "purr_test.h"

#include <string.h>

static purr_world world;

static purr_entity guard(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Guard(&world, e)) return e;
    }
    return (purr_entity){0};
}

static Guard g(void) { return purr_get_Guard(&world, guard()); }

static void set_mode(const Mode mode)
{
    Guard set = g();
    set.mode = mode;
    purr_set_Guard(&world, guard(), set);
}

static bool text_is(const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&world.heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4 && (!purr_has_Guard(&world, guard()) || g().machine.changes == 0); i++) purr_world_tick(&world);
}

static int entered(void) { return g().machine.entered; }

PURR_TEST(machine_statement_enters_simulates_and_leaves)
{
    start(); // Idle has nothing to run
    PURR_CHECK(entered() == 0 && g().machine.changes == 1 && text_is(g().moves, ""));
    set_mode(Mode_Chase);
    purr_world_tick(&world);
    PURR_CHECK(entered() == 1 && g().machine.changes == 2 && text_is(g().moves, "es"));
    purr_world_tick(&world);
    PURR_CHECK(entered() == 1 && g().machine.changes == 2 && text_is(g().moves, "ess"));
    set_mode(Mode_Nowhere); // a value no state is given for: Chase is left, by a block, and nothing is entered or run
    purr_world_tick(&world);
    PURR_CHECK(entered() == -1 && g().machine.changes == 3 && text_is(g().moves, "essxy"));
    set_mode(Mode_Rest);
    purr_world_tick(&world);
    const bool even = text_is(g().moves, "essxyr");
    PURR_CHECK(entered() == 2 && (even || text_is(g().moves, "essxyR")));
    purr_world_tick(&world);
    PURR_CHECK(text_is(g().moves, even ? "essxyrR" : "essxyRr"));
    purr_world_free(&world);
}

// `mind` and `other` run each tick, and See succeeds at every second asking, by either:
//   1  mind: See fails, the block's success is turned to a failure, the repeat says b (1 of 3)      other: waits
//   2  mind: b (2 of 3)                                                                             other: See succeeds
//   3  mind: b (3 of 3), a success: the root is done                                                other: waits
//   4  mind: See fails, the block, b                                                                other: See succeeds
//   5  mind: b                                                                                      other: waits
//   6  mind: b, done                                                                                other: See fails
//   7  mind: See succeeds, a: done                                                                  other: waits
//   8  mind: See fails, the block, b                                                                other: See succeeds
PURR_TEST(tree_statement_runs_its_nodes_in_their_turn)
{
    static const struct {
        const char *log;
        int seen, blocks;
        BehaviorTrees_Status said;
    } want[] = {
        {"b", 1, 1, BehaviorTrees_Status_Running},        {"bb", 2, 1, BehaviorTrees_Status_Running},
        {"bbb", 2, 1, BehaviorTrees_Status_Success},      {"bbbb", 4, 2, BehaviorTrees_Status_Success},
        {"bbbbb", 4, 2, BehaviorTrees_Status_Success},    {"bbbbbb", 5, 2, BehaviorTrees_Status_Success},
        {"bbbbbba", 6, 2, BehaviorTrees_Status_Success},  {"bbbbbbab", 8, 3, BehaviorTrees_Status_Success},
    };
    start();
    for (int i = 0; i < 8; i++) {
        PURR_CHECK(text_is(g().log, want[i].log) && g().seen == want[i].seen && g().blocks == want[i].blocks && g().said == want[i].said);
        purr_world_tick(&world);
    }
    purr_world_free(&world);
}

PURR_TEST(a_function_named_machine_or_tree_is_called_as_any_other)
{
    start();
    PURR_CHECK(g().machine_calls == 8);
    purr_world_free(&world);
}
