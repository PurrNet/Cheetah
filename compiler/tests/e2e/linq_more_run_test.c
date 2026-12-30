// LINQ's rest written in a simulated class is in the simulation what it is in C# (compiler/csharp/tests/linq-more,
// whose lowered Purr this is), beside linq_run_test.c: text in order (OrderBy and ThenBy by a string at a list's end
// and at a best row's, Min and Max of text, CompareTo, string.Compare, string.CompareOrdinal, case ignored, a comparer
// of text, a list of text sorted, a sort's comparison of text), MinBy and MaxBy, queries, and a sort with more steps
// after it; and the steps that said write the loops (SelectMany, Zip, Chunk, Append, Prepend, DefaultIfEmpty, Union,
// Except, Intersect, Cast, OfType, SequenceEqual, GroupBy, Join); and a sort in an order of the game's own (a comparer
// class, a static method by its name, Comparer<T>.Create and .Default, an anonymous method, a StringComparer,
// Array.Sort). No number here is worked out by hand but the two sorts of equal elements: linq_more_run_csharp.h is the
// fixture's own linq-more.csharp.expected, which purr-cs writes by compiling the same C# files as plain C#, calling
// each [Simulate] method in the order it is declared and writing every field down after each tick
// (compiler/csharp/Cli/PlainRun.cs).

// The 20 rows of Shelf.Orders sorted by weight alone, as the simulation's sort keeps equal ones: in the order they
// came. .NET's List.Sort and Array.Sort give another order of the same rows (an introsort, which promises none): the
// fixture's C# run writes it down, and this is held to the stable order instead, worked out here.
static int tied_in_order(int ticks)
{
    int h = 17;
    for (int weight = 0; weight < 3; weight++)
        for (int id = 0; id < 20; id++)
            if ((id * 7 + ticks) % 3 == weight) h = (h * 31 + id + 1000) % 1000003;
    return h;
}

#include "game.h"
#include "linq_more_run_csharp.h"
#include "purr_test.h"

static purr_world world;

static bool shelf(Shelf *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Shelf(&world, e)) continue;
        *out = purr_get_Shelf(&world, e);
        return true;
    }
    return false;
}

// The same as C# gives: a whole number or a bool as a number
#define SAME(field) PURR_CHECK((long long)s.field == (long long)c->field)

PURR_TEST(linq_more_is_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Shelf s = {0};
    // The scene's entities are made in the first tick: the ticks until the Shelf has run once count for nothing
    for (int i = 0; i < 4 && !(shelf(&s) && s.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(shelf(&s) && s.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Shelf / sizeof CSHARP_Shelf[0]);
    PURR_CHECK(ticks == 24);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_CHECK(shelf(&s));
        const csharp_Shelf *c = &CSHARP_Shelf[k - 1];
        PURR_CHECK(c->ticks == k);
        SAME(ticks);
        // An order by text: at a list's end, at a best row's, the least and the greatest, compared, sorted
        SAME(sortedByKindThenName);
        SAME(firstByName);
        SAME(lastByName);
        SAME(firstByNameDown);
        SAME(thenByName);
        SAME(thenByNameLast);
        SAME(leastLength);
        SAME(leastFirst);
        SAME(greatestLength);
        SAME(greatestFirst);
        SAME(maxNameLength);
        SAME(compared);
        SAME(comparedStatic);
        SAME(comparedOrdinal);
        SAME(comparedIgnoringCase);
        SAME(comparedUnder);
        SAME(comparedCase);
        SAME(comparedCaseIgnored);
        SAME(ordinalSorted);
        SAME(ignoringCaseSorted);
        SAME(sortedNames);
        SAME(sortedDown);
        SAME(sortedByLength);
        SAME(sortedOrdinal);
        SAME(itemsByName);
        SAME(itemsByNameThenId);
        // Equal text keys: which of them First and Last take, and a sort keeping them in the list's order
        SAME(firstByTag);
        SAME(lastByTag);
        SAME(firstByTagDown);
        SAME(lastByTagDown);
        SAME(itemsByTag);
        SAME(itemsByTagDown);
        // MinBy and MaxBy: the first of equal keys, by text, a comparer of text, after a Where and a Select
        SAME(leastByThree);
        SAME(greatestByThree);
        SAME(leastByTag);
        SAME(greatestByTag);
        SAME(greatestIgnoringCase);
        SAME(leastHeavy);
        SAME(longestName);
        // Queries: where, orderby with a second key, let, select, into, over text, over a chain, and calls after
        SAME(queried);
        SAME(queriedFirst);
        SAME(queriedSum);
        SAME(queriedList);
        SAME(queriedNames);
        SAME(queriedLetSorted);
        SAME(queriedInto);
        SAME(queriedLooped);
        SAME(queriedChars);
        SAME(queriedFromChain);
        SAME(queriedThenCalls);
        SAME(queriedMax);
        // A sort with steps after it that read its order: the sorted list, then a loop over it
        SAME(stagedWhere);
        SAME(stagedSkip);
        SAME(stagedTake);
        SAME(stagedPlace);
        SAME(stagedTotal);
        SAME(stagedWhile);
        SAME(stagedDistinct);
        // A culture named: the ordinal order
        SAME(cultureSorted);
        SAME(cultureCompared);
        // SelectMany and a query's second `from`: a loop inside the chain's
        SAME(flattened);
        SAME(flattenedFirst);
        SAME(flattenedPairs);
        SAME(flattenedQuery);
        SAME(flattenedLooped);
        SAME(flattenedTaken);
        SAME(flattenedFound);
        SAME(flattenedBroken);
        // Zip, Chunk, Append and Prepend
        SAME(zipped);
        SAME(zippedPairs);
        SAME(chunked);
        SAME(chunkedLast);
        SAME(chunksLooped);
        SAME(appended);
        SAME(prepended);
        SAME(appendedFirst);
        SAME(prependedFirst);
        SAME(appendedFound);
        // DefaultIfEmpty
        SAME(defaulted);
        SAME(defaultedSome);
        SAME(defaultedCount);
        // Union, Except, Intersect, Cast, OfType and SequenceEqual
        SAME(united);
        SAME(unitedCount);
        SAME(excepted);
        SAME(intersected);
        SAME(exceptedSet);
        SAME(intersectedCount);
        SAME(unitedTwice);       // ...of a list that has each weight twice: each once
        SAME(exceptedTwice);
        SAME(setTested);
        SAME(setKept);
        SAME(intersectedTwice);
        SAME(cast);
        SAME(ofType);
        SAME(sameAsCopy);
        SAME(sameAsOther);
        SAME(sameFloats);
        SAME(sameShorter);
        // GroupBy: the groups in the order their keys are first met, each group's rows in the order they came
        SAME(grouped);
        SAME(groupedKeys);
        SAME(groupedSums);
        SAME(groupedWhere);
        SAME(groupedSorted);
        SAME(groupedDict);
        SAME(groupedQuery);
        SAME(groupedBest);
        SAME(groupedLongest);
        SAME(groupedByFlag);
        SAME(groupedRows);
        SAME(groupedLooped);
        SAME(groupedLast);
        SAME(groupedTop);
        SAME(groupedKept);
        SAME(groupedMixed);
        // Join, and AddRange of more than one loop and of what groups give
        SAME(joined);
        SAME(joinedQuery);
        SAME(joinedBins);
        SAME(addedMany);
        // Rows made as they go, `new Line { id = ..., weight = ... }`: a Select's, a query's, a group's, a pair's
        SAME(madeList);
        SAME(madeQuery);
        SAME(madeFiltered);
        SAME(madeLooped);
        SAME(madeGroups);
        SAME(madeJoined);
        SAME(madePairs);
        SAME(madeBeside);
        SAME(madeBest);
        // A sort in an order of the game's own: a comparer class (its Compare an expression, and statements), a static
        // method by its name, Comparer<T>.Create, an anonymous method, Comparer<T>.Default, StringComparer.Ordinal and
        // OrdinalIgnoreCase; Array.Sort of a local and of a field; Comparer<T>.Default handed to OrderBy and MaxBy
        SAME(byComparer);
        SAME(byComparerBlock);
        SAME(byMethod);
        SAME(byCreate);
        SAME(byDelegate);
        SAME(byDefault);
        SAME(byOrdinal);
        SAME(byIgnoringCase);
        SAME(arraySorted);
        SAME(arrayByLambda);
        SAME(arrayByComparer);
        SAME(arrayByMethod);
        SAME(fieldArraySorted);
        SAME(defaultFirst);
        SAME(defaultMax);
        SAME(sortedCopyFirst);
        SAME(settledFirst);
        // `[key] = value` in a new Dictionary
        SAME(keyed);
        // ...and equal elements, more of them than .NET sorts by insertion: in the order they came, not .NET's
        PURR_CHECK(s.tiedByComparer == tied_in_order(k));
        PURR_CHECK(s.tiedByLambda == tied_in_order(k));
    }
    purr_world_free(&world);
}
