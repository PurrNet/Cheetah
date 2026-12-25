// .NET's collections and text as the C# front end lowers them (compiler/csharp/tests/identity-lists, whose expected
// Purr this game is), run: a list's AddRange, RemoveAll, Reverse and Sort, a Queue and a Stack, a set's UnionWith
// and ExceptWith, a dictionary's TryAdd, GetValueOrDefault, Keys and Values, string.Format, a number's format and
// a StringBuilder. Every number and every text is worked out by hand from the C#.
//
// Three units (hp 3, 0 and 5) and one depot, which names the three and keeps 5, 1 and 3 in `extra`. Each tick the
// depot's `scores` are made again, so what is read of them is the same in every tick; its queues, its stack and its
// journal go on from tick to tick.
#include <stddef.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
static purr_entity UNIT[3], DEPOT;

static void start(void)
{
    purr_world_init(&world, 0.1f);
    for (int i = 0; i < 3; i++) UNIT[i] = purr_entity_in_slot(&world.entities, (uint32_t)(1 + i));
    DEPOT = purr_entity_in_slot(&world.entities, 4);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Depot depot(void)
{
    return purr_get_Depot(&world, DEPOT);
}

static bool text_is(const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&world.heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

static int score(const Depot *d, int i)
{
    const int32_t *at = purr_list_at(d->scores, i, sizeof(int32_t));
    return at ? *at : -99;
}

// AddRange of what is listed, of a list, of a chain and of the list itself; RemoveAll; Reverse; Sort
PURR_TEST(identity_lists_a_lists_own_loops)
{
    start();
    PURR_REQUIRE(purr_has_Depot(&world, DEPOT) && purr_has_Unit(&world, UNIT[2]));
    ticks(1);
    const Depot d = depot();
    // 4 -1 0 2, then 5 1 3, then 5 3, then all nine again
    PURR_CHECK(d.doubledCount == 18);
    PURR_CHECK(d.removedCount == 14);                       // -1 and 0 went, twice each
    PURR_CHECK(d.reversedFirst == 3 && d.reversedLast == 4); // 4 2 5 1 3 5 3 4 2 5 1 3 5 3, turned round
    PURR_CHECK(d.sortedFirst == 1 && d.sortedLast == 5);
    PURR_CHECK(d.downFirst == 9 && d.contains);             // From the most, 9 put second and the first taken out
    PURR_CHECK(d.indexOf == 4);                             // 9 5 5 5 4
    PURR_CHECK(d.total == 1514);                            // The copy has 15, the list still 14
    PURR_CHECK(d.again == 15);                              // One 9 added by the chain over the list itself
    static const int want[14] = {9, 5, 5, 5, 4, 4, 3, 3, 3, 3, 2, 2, 1, 1};
    PURR_CHECK(purr_list_count(d.scores) == 14);
    for (int i = 0; i < 14; i++) PURR_CHECK(score(&d, i) == want[i]);
}

// RemoveAll over a list of references reads each one's component
PURR_TEST(identity_lists_remove_all_over_references)
{
    start();
    ticks(1);
    Depot d = depot();
    PURR_CHECK(d.unitCount == 3);
    PURR_REQUIRE(purr_list_count(d.units) == 2);
    PURR_CHECK(purr_entity_equal(*(const purr_entity *)purr_list_at(d.units, 0, sizeof(purr_entity)), UNIT[0]));
    PURR_CHECK(purr_entity_equal(*(const purr_entity *)purr_list_at(d.units, 1, sizeof(purr_entity)), UNIT[2]));
    ticks(1);
    d = depot();
    PURR_CHECK(d.unitCount == 2 && purr_list_count(d.units) == 2);
}

// A queue: Enqueue, Dequeue, Peek, Count, Contains and a foreach from its first element
PURR_TEST(identity_lists_queue)
{
    start();
    ticks(1);
    Depot d = depot();
    PURR_CHECK(d.taken == 0 && d.peeked == 1 && d.queued == 2); // 1 10
    PURR_CHECK(d.queueOrder == 13);                             // 1 * 3 + 10
    PURR_CHECK(d.queueHas && !d.queueHasNot);
    PURR_CHECK(d.laterCount == 16);                             // A local queue: 5 taken, 6 left
    ticks(1);
    d = depot();
    PURR_CHECK(d.taken == 1 && d.peeked == 10 && d.queued == 3); // 10 2 20
    PURR_CHECK(d.queueOrder == 116);
    PURR_CHECK(d.queueHas);
    ticks(1);
    d = depot();
    PURR_CHECK(d.taken == 10 && d.peeked == 2 && d.queued == 4); // 2 20 3 30
    PURR_CHECK(d.queueOrder == 273);
    PURR_CHECK(!d.queueHas);                                    // What was taken is in the queue no more
    // Cleared in the twentieth tick
    ticks(18);
    d = depot();
    PURR_CHECK(d.ticks == 21);
    PURR_CHECK(d.taken == 0 && d.peeked == 21 && d.queued == 2 && d.queueOrder == 273); // 21 210
}

// A queue that is taken from: what was taken is dropped once it is half of the list, and an empty one gives zero
PURR_TEST(identity_lists_queue_taken_from)
{
    start();
    ticks(1);
    PURR_CHECK(depot().burstSum == 3 && depot().burstLeft == 37);   // 0 to 39 put in, 0, 1 and 2 taken
    ticks(5);
    PURR_CHECK(depot().burstSum == 153 && depot().burstLeft == 22); // 0 to 17
    PURR_CHECK(purr_list_count(depot().burst.items) == 40 && depot().burst.head == 18); // Nothing moved yet
    ticks(1);
    PURR_CHECK(depot().burstSum == 210 && depot().burstLeft == 19); // 18, 19 and 20
    // The twenty taken were dropped when they were half of the list, and one more was taken since
    PURR_CHECK(purr_list_count(depot().burst.items) == 20 && depot().burst.head == 1);
    ticks(1);
    PURR_CHECK(depot().burstSum == 276 && depot().burstLeft == 16);
    ticks(5);
    PURR_CHECK(depot().burstSum == 741 && depot().burstLeft == 1);
    ticks(1);
    PURR_CHECK(depot().burstSum == 780 && depot().burstLeft == 0);  // 39, and two of an empty queue
    PURR_CHECK(purr_list_count(depot().burst.items) == 0 && depot().burst.head == 0);
    ticks(1);
    PURR_CHECK(depot().burstSum == 780 && depot().burstLeft == 0);
}

// A stack: Push, Pop, Peek, Count, Contains and a foreach from its top
PURR_TEST(identity_lists_stack)
{
    start();
    ticks(1);
    Depot d = depot();
    PURR_CHECK(d.top == 101 && d.popped == 0 && d.stacked == 2); // 1 101
    PURR_CHECK(d.stackOrder == 304);                             // 101 * 3 + 1
    PURR_CHECK(d.stackHas);
    PURR_CHECK(d.pileTop == 113);                                // A stack of the scores: 1 on top, 13 under it
    ticks(1);
    d = depot();
    PURR_CHECK(d.top == 102 && d.popped == 102 && d.stacked == 3); // 1 101 2
    PURR_CHECK(d.stackOrder == 322);
    ticks(1);
    d = depot();
    PURR_CHECK(d.top == 103 && d.popped == 103 && d.stacked == 4); // 1 101 2 3
    PURR_CHECK(d.stackOrder == 403);
    ticks(18);
    d = depot();
    PURR_CHECK(d.top == 121 && d.popped == 0 && d.stacked == 2 && d.stackOrder == 384 && !d.stackHas); // 21 121
}

// A set's UnionWith and ExceptWith, a dictionary's TryAdd, GetValueOrDefault, Keys and Values
PURR_TEST(identity_lists_set_and_dictionary)
{
    start();
    ticks(1);
    const Depot d = depot();
    PURR_CHECK(d.seenCount == 3);       // 9 5 4 3 2 1, less 5, 1 and 3
    PURR_CHECK(d.seenOrder == 942);     // In the order they were added
    PURR_CHECK(d.stockCount == 3);      // 1: 5 (not 50), 2: 7, 3: 9
    PURR_CHECK(d.got == 7);
    PURR_CHECK(d.gotDefault == 42);     // Zero for a key that is not there, or what the call gives
    PURR_CHECK(d.keyOrder == 123 && d.valueOrder == 579);
    PURR_CHECK(d.chained == 2122);      // 21 in all, two keys over 1, two values over 6
    PURR_CHECK(d.pairs == 46);          // 5 + 14 + 27
}

// string.Format, ToString with a format, an interpolation's format and a StringBuilder
PURR_TEST(identity_lists_text)
{
    start();
    ticks(1);
    Depot d = depot();
    PURR_CHECK(text_is(d.line, "1514 of 2.5 (04)"));
    PURR_CHECK(text_is(d.formats, "2.50" "01514" "2.5" "04" "2.5/04/5EA" "2.5" "3"));
    PURR_CHECK(d.builtLength == 17);
    PURR_CHECK(text_is(d.built, "hp 4/\ndone\n4:2.50"));
    PURR_CHECK(text_is(d.cleared, "x"));
    PURR_CHECK(text_is(d.upper, "HP 4/\nDONE\n4:2.50"));
    PURR_CHECK(d.blank == 0);
    PURR_CHECK(text_is(d.kept, "1;"));
    PURR_CHECK(text_is(d.joined, "1 is 2.5a1?\n")); // Values with text written in them, joined on
    ticks(2);
    d = depot();
    PURR_CHECK(text_is(d.kept, "1;2;3;"));
    PURR_CHECK(text_is(d.joined, "3 is late 2.5b3!\n"));
    PURR_CHECK(text_is(d.line, "1514 of 2.5 (04)"));
}
