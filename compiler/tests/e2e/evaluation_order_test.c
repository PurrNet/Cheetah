#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

// The index-th entity Main's Setup spawns: the Main scene itself is the first entity.
static purr_entity slot(const uint32_t index)
{
    return purr_entity_in_slot(&world.entities, index + 1);
}

static int32_t thing_id(const uint32_t index)
{
    if (!purr_has_Thing(&world, slot(index))) return -1;
    return purr_get_Thing(&world, slot(index)).id;
}

PURR_TEST(evaluation_order_siblings_left_to_right)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(thing_id(0) == 1);
    PURR_CHECK(thing_id(1) == 2);
    const Pair p = purr_get_Pair(&world, slot(2));
    PURR_REQUIRE(purr_has_Pair(&world, slot(2)));
    PURR_CHECK(purr_entity_equal(p.a, slot(0)));
    PURR_CHECK(purr_entity_equal(p.b, slot(1)));
}

PURR_TEST(evaluation_order_follows_source_not_field_order)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(thing_id(3) == 4);
    PURR_CHECK(thing_id(4) == 3);
    const Pair p = purr_get_Pair(&world, slot(5));
    PURR_REQUIRE(purr_has_Pair(&world, slot(5)));
    PURR_CHECK(purr_entity_equal(p.a, slot(4)));
    PURR_CHECK(purr_entity_equal(p.b, slot(3)));
}

PURR_TEST(evaluation_order_method_object_before_arguments)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(thing_id(6) == 5);
    PURR_CHECK(thing_id(7) == 6);
    const Link l = purr_get_Link(&world, slot(6));
    PURR_REQUIRE(purr_has_Link(&world, slot(6)));
    PURR_CHECK(purr_entity_equal(l.target, slot(7)));
}

// The cases below hold on every platform and at every optimization level:
// each number is what left to right gives, and C, left to pick an order, gives
// others on some of them (clang goes right to left on Windows).

static void one_tick(void)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
}

PURR_TEST(evaluation_order_calls_that_write_run_left_to_right)
{
    one_tick();
    const Calls c = world.Calls;
    PURR_CHECK(c.arguments == 12);
    PURR_CHECK(c.operators == -5); // 1 - 2 * 3
    PURR_CHECK(c.vector.x == 1 && c.vector.y == 2 && c.vector.z == 3);
    PURR_CHECK(c.fields.b == 1 && c.fields.a == 2);
    PURR_CHECK(c.nested == 154); // Pack(12, 34)
    PURR_CHECK(c.helper == 154);
    PURR_CHECK(c.mixed == 24); // 12 + 3 * 4
    PURR_CHECK(c.list == 123);
    PURR_CHECK(c.operatorCalls == 12);
    PURR_CHECK(c.methods == 12);
    PURR_CHECK(c.external == 12);
}

PURR_TEST(evaluation_order_reads_keep_their_turn_beside_writes)
{
    one_tick();
    const Reads r = world.Reads;
    PURR_CHECK(r.before == 1);    // Pack(0, 1)
    PURR_CHECK(r.after == 11);    // Pack(1, 1)
    PURR_CHECK(r.between == 112); // Pack3(1, 1, 2)
    PURR_CHECK(r.operandBefore == 1);
    PURR_CHECK(r.operandAfter == 11);
    PURR_CHECK(r.whole == 1);
    PURR_CHECK(r.returned == 11); // Pack3(0, 1, 1)
    PURR_CHECK(r.compound == 11); // 5 + 6
    PURR_CHECK(r.localBefore == 12);
    PURR_CHECK(r.localAfter == 22);
    PURR_CHECK(r.localCompound == 3); // 1 + 2
    PURR_CHECK(r.operatorRead == 1);
    PURR_CHECK(r.external == 1);
}

PURR_TEST(evaluation_order_color_vectors_run_once_left_to_right)
{
    one_tick();
    const Colors c = world.Colors;
    PURR_CHECK(c.once.r == 1 && c.once.g == 2 && c.once.b == 2 && c.once.a == 1);
    PURR_CHECK(c.onceCount == 2);
    PURR_CHECK(c.middle.r == 1 && c.middle.g == 2 && c.middle.b == 4 && c.middle.a == 3);
    PURR_CHECK(c.middleCount == 3);
    PURR_CHECK(c.paired.r == 1 && c.paired.g == 2 && c.paired.b == 2 && c.paired.a == 4);
    PURR_CHECK(c.pairedCount == 2);
    PURR_CHECK(c.external.r == 1 && c.external.g == 2 && c.external.b == 2 && c.external.a == 1);
    PURR_CHECK(c.externalCount == 2);
    PURR_CHECK(c.before.r == 1 && c.before.g == 2 && c.before.b == 0 && c.before.a == 1);
    PURR_CHECK(c.after.r == 0 && c.after.g == 3 && c.after.b == 4 && c.after.a == 1);
}

PURR_TEST(evaluation_order_methods_read_their_value_as_they_run)
{
    one_tick();
    const Reads r = world.Reads;
    PURR_CHECK(r.receiver == 11);   // Bump, then Plus on what it left
    PURR_CHECK(r.mutReceiver == 2); // Bump, then Add(1)
    PURR_CHECK(r.ownMethods == 11);
    PURR_CHECK(r.methodBefore == 1); // Plus(0) on 0, then Bump
}

PURR_TEST(evaluation_order_readonly_receivers_keep_their_own_containers)
{
    one_tick();
    const ReceiverCopies r = world.ReceiverCopies;
    PURR_CHECK(r.field == 1 && r.fieldChanged == 9);
    PURR_CHECK(r.local == 1 && r.localChanged == 9);
    PURR_CHECK(r.whole == 1 && r.wholeChanged == 9);
    PURR_CHECK(r.replaced == 1 && r.replacedChanged == 9);
    PURR_CHECK(r.own == 1 && r.ownChanged == 9);
    PURR_CHECK(r.nestedField == 1 && r.nestedFieldChanged == 9);
    PURR_CHECK(r.afterArguments == 23 && r.afterChanged == 9);
    PURR_CHECK(r.rows == 1 && r.rowsChanged == 9);
    PURR_CHECK(r.scores == 1 && r.scoresChanged == 9);
    PURR_CHECK(r.words && r.wordsChanged);
    PURR_CHECK(r.set == 1 && r.setChanged == 0);
}

PURR_TEST(evaluation_order_failing_calls_keep_their_turn)
{
    one_tick();
    const Reads r = world.Reads;
    PURR_CHECK(r.orElse == 7);      // Pack(0, 7): the first Even fails
    PURR_CHECK(r.orValue == 12);    // Pack(1, 2)
    PURR_CHECK(r.defaulted == 122); // Pack3(1, 2, 2)
}

PURR_TEST(evaluation_order_parts_run_only_when_they_would)
{
    one_tick();
    const Parts p = world.Parts;
    PURR_CHECK(!p.andStops && p.andStopsTrace == 1);
    PURR_CHECK(p.andRuns && p.andRunsTrace == 12);
    PURR_CHECK(p.orStops && p.orStopsTrace == 1);
    PURR_CHECK(p.pick == 12);
    PURR_CHECK(p.pickOne == 1 && p.pickOneCount == 1);
    PURR_CHECK(p.sides == 43); // Pack(2 + 2, 3)
    PURR_CHECK(p.converted == 22); // Two calls, and half of the second's 2
    PURR_CHECK(p.beside == 1 && p.besideTrace == 11);
    PURR_CHECK(p.inside);
    PURR_CHECK(p.afterAnd);
}

PURR_TEST(evaluation_order_conditions_read_before_their_calls)
{
    one_tick();
    const Parts p = world.Parts;
    PURR_CHECK(p.rounds == 3 && p.roundsCount == 4); // Pack(0, 1), Pack(1, 2), Pack(2, 3), and Pack(3, 4) ends it
    PURR_CHECK(p.branch == 1);
    PURR_CHECK(p.section == 1);
}

PURR_TEST(evaluation_order_lists_maps_and_grids)
{
    one_tick();
    const Bags b = world.Bags;
    PURR_CHECK(b.listRead == 23);
    PURR_CHECK(b.listCopy == 9);    // (1 + 2) * 3: the list as it was
    PURR_CHECK(b.listElement == 7); // The element Push added
    PURR_CHECK(b.listRemove == 12);
    PURR_CHECK(b.byIndex == 15 && b.indexedCount == 2); // 0, 1, 5: each index ran once
    PURR_CHECK(b.listCompound == 4);                    // 1 + 3
    PURR_CHECK(b.ownList == 15);                        // The 1 it was given, then the 5 it wrote
    PURR_CHECK(b.setAdd == 10);
    PURR_CHECK(b.setCount == 11);
    PURR_CHECK(b.mapRead == 59);
    PURR_CHECK(b.mapRemove == 10);
    PURR_CHECK(b.gridBefore == 1);
    PURR_CHECK(b.gridAfter == 22);
}

PURR_TEST(evaluation_order_text_reads_before_it_changes)
{
    one_tick();
    const Bags b = world.Bags;
    PURR_CHECK(b.interpolated);
    PURR_CHECK(b.joined);
    PURR_CHECK(b.textRead);
}

PURR_TEST(evaluation_order_a_call_read_twice_runs_once)
{
    one_tick();
    const Bags b = world.Bags;
    PURR_CHECK(b.once == 12);
    PURR_CHECK(b.swizzled == 12);
    PURR_CHECK(b.externalOnce == 12);
}

PURR_TEST(evaluation_order_components_and_what_spawns_are_given)
{
    one_tick();
    const Walker w = purr_get_Walker(&world, slot(8));
    PURR_REQUIRE(purr_has_Walker(&world, slot(8)));
    PURR_CHECK(w.seen == 34 && w.steps == 4);

    const purr_entity marked = world.Marks.marked;
    PURR_REQUIRE(purr_has_Mark(&world, marked) && purr_has_Extra(&world, marked));
    const Mark m = purr_get_Mark(&world, marked);
    PURR_CHECK(m.first == 1 && m.second == 1 && m.third == 2);
    const Extra e = purr_get_Extra(&world, marked);
    PURR_CHECK(e.first == 0 && e.second == 1);
    PURR_CHECK(world.Marks.heardFirst == 0 && world.Marks.heardSecond == 1);
}

PURR_TEST(evaluation_order_a_task_gets_its_arguments_in_order)
{
    one_tick();
    PURR_CHECK(world.Marks.started == 0);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(world.Marks.started == 1); // Pack(0, 1)
}

PURR_TEST(evaluation_order_local_fields_in_a_view)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_REQUIRE(purr_has_Box_local(&local, slot(9)));
    PURR_CHECK(purr_get_Box_local(&local, slot(9)).seen == 1); // Pack(0, 1)
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(purr_get_Box_local(&local, slot(9)).seen == 12);
    PURR_CHECK(purr_get_Box_local(&local, slot(9)).hits == 2);
}

// A Random's methods step it, so they're calls that write: the same numbers,
// in the same places, as rolling one after another, and the state read beside
// a roll is the one before it or after it, as it's written.
PURR_TEST(evaluation_order_rolls_keep_their_turn)
{
    one_tick();
    purr_random r = purr_random_seeded(1);
    const float x = purr_random_next_float(&r);
    const float y = purr_random_next_float(&r);
    const int32_t tens = purr_random_next_int_below(&r, 10);
    const int32_t ones = purr_random_next_int_below(&r, 10);
    const int64_t before = r.state;
    purr_random_next_int_below(&r, 10);
    purr_random_next_int_below(&r, 10);
    const int64_t after = r.state;
    const Rolls rolls = world.Rolls;
    PURR_CHECK(rolls.pair.x == x && rolls.pair.y == y);
    PURR_CHECK(rolls.digits == tens * 10 + ones);
    PURR_CHECK(rolls.before == before); // State(random.state, random.NextInt(10)): read, then rolled
    PURR_CHECK(rolls.after == after);   // Rolled(random.NextInt(10), random.state): rolled, then read
    PURR_CHECK(rolls.random.state == after);
}

// A call that makes a variable through `out` writes it: what's read beside
// the call is read in its turn, before it or after it, as it's written.
PURR_TEST(evaluation_order_out_arguments_keep_their_turn)
{
    one_tick();
    const Outs outs = world.Outs;
    PURR_CHECK(outs.after == 11);    // Count(t, out var first) * 10 + first: 1, then its square
    PURR_CHECK(outs.before == 724);  // seen * 100 + Count(t, out seen) * 10 + seen: 7, then 2, then 4
    PURR_CHECK(outs.pair == 365);    // Pack3(Count(out var a), Count(out var b), a + b): 3, 4, and 9 + 16
    PURR_CHECK(outs.same == 5636);   // Pack(Count(out seen), Count(out seen)) * 100 + seen: 5, 6, and 36
    PURR_CHECK(outs.passed == 3719); // Pack3(seen, Count(out seen), seen): 36, then 7, then 49
    PURR_CHECK(outs.looked == 1140); // score * 1000 + (TryGet(4, out score) ? 100 : 0) + score: 1, found, 40
}

PURR_TEST(evaluation_order_awaited_named_arguments_keep_their_turn)
{
    one_tick();
    const AwaitOrders a = world.AwaitOrders;
    PURR_CHECK(a.named == 210);
    PURR_CHECK(a.mixed == 132);
    PURR_CHECK(a.before == 870);
    PURR_CHECK(a.after == 880);
    PURR_CHECK(a.made == 930 && a.tally.n == 3);
    PURR_CHECK(a.delayed == 0 && a.count == 0);
    purr_world_tick(&world);
    PURR_CHECK(world.AwaitOrders.delayed == 21);
    PURR_CHECK(world.AwaitOrders.count == 2); // Its arguments ran once, before the wait
}
