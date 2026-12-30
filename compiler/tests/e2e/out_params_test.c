#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

static bool said(const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&world.heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

static int32_t int_at(const purr_list l, const int i)
{
    const int32_t *v = purr_list_read(&world.heap, l, i, sizeof(int32_t));
    return v ? *v : -999;
}

// The world after its first tick: every case ran once.
static void start(void)
{
    purr_world_free(&world);
    world = (purr_world){0};
    purr_world_init(&world, 0.1f);
    purr_world_tick(&world);
}

PURR_TEST(out_var_in_an_if_is_the_enclosing_blocks)
{
    start();
    const Calls *c = &world.Calls;
    PURR_CHECK(c->found == 1);
    PURR_CHECK(c->foundX == 20.0f);
    PURR_CHECK(c->afterX == 20.0f); // Read after the if that declared it
    PURR_CHECK(c->missedX == 1.0f); // The else's: nothing found, so the default
}

PURR_TEST(out_arguments_declare_assign_and_discard)
{
    start();
    const Calls *c = &world.Calls;
    PURR_CHECK(c->whole == 3);
    PURR_CHECK(c->rest == 0.25f);
    PURR_CHECK(c->typedWhole == 7);
    PURR_CHECK(c->existingRest == 0.75f);
    PURR_CHECK(c->changed == 109); // `out mut var`, changed after its call
    PURR_CHECK(c->namedWhole == 6);
    PURR_CHECK(c->namedRest == 0.25f);
    PURR_CHECK(PURR_AT(&world, arch0_Body, Body, 0).hits == 4); // A field of a mut component
}

PURR_TEST(out_parameters_of_methods)
{
    start();
    const Calls *c = &world.Calls;
    PURR_CHECK(c->enough);
    PURR_CHECK(c->power == 5);
    PURR_CHECK(c->spent);
    PURR_CHECK(c->left == 3);
    PURR_CHECK(c->stats.power == 3); // The mut method changed its value too
}

PURR_TEST(out_text_lists_and_structs_with_text)
{
    start();
    const Calls *c = &world.Calls;
    PURR_CHECK(said(c->label, "n7"));
    PURR_CHECK(c->labelLength == 3);
    PURR_CHECK(purr_list_read_count(&world.heap, c->made) == 4);
    PURR_CHECK(int_at(c->made, 3) == 9);
    PURR_CHECK(c->squares == 7);
    PURR_CHECK(c->named.power == 6);
    PURR_CHECK(said(c->named.name, "p6"));
    PURR_CHECK(c->namedLength == 14);
    // A struct made a field at a time, one of them by a call
    PURR_CHECK(c->packed.a == 4 && c->packed.b == 2.0f);
    PURR_CHECK(c->packedOdd.a == 0 && c->packedOdd.b == -1.0f);
}

PURR_TEST(out_parameters_passed_on_and_through_conditions)
{
    start();
    const Calls *c = &world.Calls;
    PURR_CHECK(c->lookedThere);
    PURR_CHECK(c->looked == 2.5f);
    PURR_CHECK(c->halved);
    PURR_CHECK(c->half == 5);
    PURR_CHECK(c->both);
    PURR_CHECK(c->halfA == 4);
    PURR_CHECK(c->halfB == 3);
    PURR_CHECK(c->chained == 265); // 1.5 found at 3, then 2.5 at 8
    PURR_CHECK(c->either == 9);
}

PURR_TEST(out_parameters_through_switches_loops_and_blocks)
{
    start();
    const Calls *c = &world.Calls;
    PURR_CHECK(c->grade == 43);
    PURR_CHECK(said(c->gradeName, "B"));
    PURR_CHECK(c->index == 1);
    PURR_CHECK(c->looped == 3); // 40, 20 and 10 halve to more than 4
    PURR_CHECK(c->picked == 40);
    PURR_CHECK(c->pickedText == 4);
    PURR_CHECK(c->ran == 2);
    PURR_CHECK(c->blocks == 2);
}

PURR_TEST(out_after_a_call_that_fails)
{
    start();
    const Fails *f = &world.Fails;
    PURR_CHECK(f->parsed == 104);
    PURR_CHECK(f->used == 2);
    PURR_CHECK(f->emptyValue == 0);
    PURR_CHECK(f->emptyUsed == 0); // It failed before assigning: the default, not the 99 it held
    PURR_CHECK(f->longUsed == 6);  // What it assigned before it failed
    PURR_CHECK(f->tried == 12);
    PURR_CHECK(f->triedUsed == 3);
    PURR_CHECK(f->isValue == 6);
    PURR_CHECK(f->isUsed == 3);
}

PURR_TEST(out_map_try_get)
{
    start();
    const Maps *m = &world.Maps;
    PURR_CHECK(m->has);
    PURR_CHECK(m->there == 1.5f);
    PURR_CHECK(!m->hasMissing);
    PURR_CHECK(m->missing == 0.0f); // No such key: the default
    PURR_CHECK(m->power == 9);
    PURR_CHECK(said(m->statName, "Sir"));
    PURR_CHECK(m->missingPower == 3); // A struct's declared default
    PURR_CHECK(m->named);
    PURR_CHECK(said(m->name, "one"));
    PURR_CHECK(said(m->noName, ""));
    PURR_CHECK(m->total == 4.0f);
    PURR_CHECK(m->count == 2);
}

PURR_TEST(out_parameters_of_c_functions)
{
    start();
    const FromC *f = &world.FromC;
    PURR_CHECK(f->halved);
    PURR_CHECK(f->half == 42);
    PURR_CHECK(!f->oddHalved);
    PURR_CHECK(f->odd == 0);
    PURR_CHECK(f->pair.a == 6);
    PURR_CHECK(f->pair.b == 3.5f);
    PURR_CHECK(f->a == 3.0f);
    PURR_CHECK(f->b.x == 1.5f && f->b.y == 2.5f && f->b.z == 3.5f);
    PURR_CHECK(f->count == 5);
    PURR_CHECK(purr_list_read_count(&world.heap, f->squares) == 5);
    PURR_CHECK(int_at(f->squares, 4) == 16);
    PURR_CHECK(f->localCount == 4);
    PURR_CHECK(f->localLast == 9);
    PURR_CHECK(f->ends.at[0] == 1 && f->ends.at[1] == 8); // An array
    PURR_CHECK(f->purrEnds == 37);
}

PURR_TEST(out_in_parallel_steps_and_comparisons)
{
    start();
    const Loops *l = &world.Loops;
    PURR_CHECK(int_at(l->values, 0) == 4);
    PURR_CHECK(int_at(l->values, 1) == 3); // Odd: left as it was
    PURR_CHECK(int_at(l->values, 2) == 5);
    PURR_CHECK(int_at(l->values, 3) == 3);
    // By their halves, the odd ones (-1) first, in the order they were
    PURR_CHECK(int_at(l->sorted, 0) == 9);
    PURR_CHECK(int_at(l->sorted, 1) == 7);
    PURR_CHECK(int_at(l->sorted, 2) == 2);
    PURR_CHECK(int_at(l->sorted, 3) == 4);
    PURR_CHECK(l->halves == 2);
}

PURR_TEST(out_locals_wait_with_their_task)
{
    start();
    PURR_CHECK(world.Later.whole == -1); // Started, and waiting
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(world.Later.waited == 1);
    PURR_CHECK(world.Later.whole == 5);
    PURR_CHECK(world.Later.rest == 0.75f);
}

PURR_TEST(out_in_handlers_and_views)
{
    start();
    PURR_CHECK(world.Poked.halved);
    PURR_CHECK(world.Poked.half == 21);
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.frames == 1);
    PURR_CHECK(local.Seen.whole == 8);
    PURR_CHECK(local.Seen.rest == 0.5f);
    PURR_CHECK(local.Seen.has);
    PURR_CHECK(local.Seen.score == 2.5f);
}

PURR_TEST(out_the_same_world_every_run)
{
    start();
    const uint64_t first = purr_world_hash(&world);
    purr_world_tick(&world);
    const uint64_t second = purr_world_hash(&world);
    start();
    PURR_CHECK(purr_world_hash(&world) == first);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == second);
}

PURR_TEST(out_declared_wherever_a_call_is)
{
    start();
    const Places *p = &world.Places;
    PURR_CHECK(p->returned == 7);  // return Half(value, out var half) ? half : -1
    PURR_CHECK(p->listed == 1409); // A foreach's list: 1 + 4 + 9, and the last
    PURR_CHECK(p->switched == 6);
    PURR_CHECK(p->stepped == 4);   // A for's step halves its own variable: 16, 8, 4, 2
    PURR_CHECK(p->byIndex == 42);  // The index's call, then the value that reads what it made
    PURR_CHECK(p->inlined == 2);   // In a function copied into its call: 2 and 4 halve to more than 0
    PURR_CHECK(p->tally.total == 105); // Results nobody reads: 5, then 100
}
