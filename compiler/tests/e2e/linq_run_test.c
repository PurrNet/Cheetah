// LINQ written in a simulated class is in the simulation what it is in C# (compiler/csharp/tests/linq-run, whose
// lowered Purr this is), each chain one loop: every step the lowering writes (Where, Select, OrderBy and
// OrderByDescending, ThenBy and ThenByDescending, Take, Skip, TakeWhile, SkipWhile, Distinct, Reverse, Concat) and
// every end (Count, LongCount, Any, All, Contains, Sum, Average, Min, Max, First, FirstOrDefault, Last,
// LastOrDefault, Single, SingleOrDefault, ElementAt, ElementAtOrDefault, Aggregate in its three forms, ToList,
// ToArray, ToDictionary, ToHashSet), over a list, an array, a queue, a stack, a set, a dictionary, its keys and values
// and Enumerable.Range, in a `foreach` and in AddRange. No number here is worked out by hand: linq_run_csharp.h is the
// fixture's own linq-run.csharp.expected, which purr-cs writes by compiling the same C# files as plain C#, calling
// each [Simulate] method in the order it is declared and writing every field down after each tick, and which its
// tests hold to the C# (compiler/csharp/Cli/PlainRun.cs). A float or a double is held to C#'s to the bit: a float
// total is added up in a double as C#'s is, and an average is the total over the count as C# divides it.

#include "game.h"
#include "linq_run_csharp.h"
#include "purr_test.h"

static purr_world world;

static bool ledger(Ledger *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Ledger(&world, e)) continue;
        *out = purr_get_Ledger(&world, e);
        return true;
    }
    return false;
}

// The same as C# gives: a whole number or a bool as a number, a float or a double to the bit
#define SAME(field) PURR_CHECK((long long)s.field == (long long)c->field)
#define EXACT(field) PURR_CHECK(s.field == c->field)

PURR_TEST(linq_is_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Ledger s = {0};
    // The scene's entities are made in the first tick: the ticks until the Ledger has run once count for nothing
    for (int i = 0; i < 4 && !(ledger(&s) && s.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(ledger(&s) && s.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Ledger / sizeof CSHARP_Ledger[0]);
    PURR_CHECK(ticks == 24);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_CHECK(ledger(&s));
        const csharp_Ledger *c = &CSHARP_Ledger[k - 1];
        PURR_CHECK(c->ticks == k);
        SAME(ticks);
        // Steps
        SAME(whereCount);
        SAME(selected);
        SAME(taken);
        SAME(takenAll);
        SAME(takenNone);
        SAME(skipped);
        SAME(takeWhile);
        SAME(skipWhile);
        SAME(distinct);
        SAME(distinctSum);
        SAME(reversedFirst);
        SAME(reversedHash);
        SAME(pageHash);
        SAME(joined);
        SAME(joinedTake);
        SAME(joinedAny);
        SAME(joinedThree);
        SAME(joinedThreeTake);
        SAME(joinedThreeFirst);
        SAME(rangeSum);
        SAME(rangeFrom);
        SAME(queueFirst);
        SAME(queueHash);
        SAME(stackHash);
        SAME(stackReversed);
        SAME(queueReversed);
        // Ends
        SAME(any);
        SAME(all);
        SAME(contains);
        SAME(count);
        SAME(longCount);
        SAME(sumInt);
        SAME(sumLong);
        EXACT(sumFloat);
        EXACT(sumFloatWide);
        EXACT(sumDouble);
        SAME(min);
        SAME(max);
        EXACT(average);
        EXACT(averageFloat);
        EXACT(averageDouble);
        EXACT(averageLong);
        SAME(first);
        SAME(firstOrDefault);
        SAME(last);
        SAME(lastOrDefault);
        SAME(single);
        SAME(singleOrDefault);
        SAME(elementAt);
        SAME(elementAtFiltered);
        SAME(elementAtOrDefault);
        SAME(byKeyCount);
        SAME(byKeyHas);
        SAME(byValueLast);
        SAME(uniqueCount);
        SAME(fold);
        SAME(folded);
        SAME(foldedResult);
        SAME(toArray);
        // Sorted: the best row with ties broken by ThenBy, a test after the sort, a list sorted by two keys
        SAME(nearest);
        SAME(nearestTie);
        SAME(lastTie);
        SAME(downTie);
        SAME(firstAfterSort);
        SAME(sortedHash);
        SAME(sortedScores);
        // A `foreach` over a chain, AddRange of one, a dictionary's keys and values, a set
        SAME(takeLoop);
        SAME(reverseLoop);
        SAME(rangeLoop);
        SAME(queueLoop);
        SAME(joinLoop);
        SAME(addedHash);
        SAME(removedHash);
        SAME(keysSum);
        SAME(valuesMax);
        SAME(entries);
        SAME(seenAbove);
    }
    purr_world_free(&world);
}
