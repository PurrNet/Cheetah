// .NET's collections written in a simulated class are in the simulation what they are in C#
// (compiler/csharp/tests/collections-run, whose lowered Purr this is): a queue of orders taken while there are any
// (TryDequeue, TryPeek, ToArray), a stack of steps (TryPop, TryPeek, ToArray), a list sorted, searched (BinarySearch,
// LastIndexOf, IndexOf of a part, FindIndex, FindLastIndex), cut (GetRange, RemoveRange, RemoveAll and how many it
// took), put back and turned round (InsertRange, Reverse of a part), added up, doubled and copied (ForEach,
// ConvertAll, CopyTo), a dictionary (TryAdd and how many, Remove with the value, ContainsValue, Keys, Values) and a
// set (RemoveWhere and how many, Overlaps, IsSubsetOf, SetEquals, SymmetricExceptWith, IntersectWith, TryGetValue, a
// list of it and a set of a list), and a dictionary of lists, each got with TryGetValue or added where it is missing
// and then added to (the list is the dictionary's own, as in C#), and one made from another with more in its braces.
// No number here is worked out by hand: collections_run_csharp.h is the fixture's
// own collections-run.csharp.expected, which purr-cs writes by compiling the same C# files as plain C#, calling each
// [Simulate] method in the order it is declared and writing every field down after each tick, and which its tests
// hold to the C# (compiler/csharp/Cli/PlainRun.cs). Each answer is also worked out a second time in the same tick by
// hand, in loops over a plain list (each field that ends in `ByHand`), and is held to that twin as well.

#include "game.h"
#include "collections_run_csharp.h"
#include "purr_test.h"

static purr_world world;

static bool stock(Stock *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Stock(&world, e)) continue;
        *out = purr_get_Stock(&world, e);
        return true;
    }
    return false;
}

// The same as C# gives, and the same as its twin by hand
#define SAME(field) PURR_CHECK((long long)s.field == (long long)c->field)
#define TWINS(field, twin) do { SAME(field); SAME(twin); PURR_CHECK((long long)s.field == (long long)s.twin); } while (0)

PURR_TEST(collections_are_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Stock s = {0};
    // The scene's entities are made in the first tick: the ticks until the Stock has run once count for nothing
    for (int i = 0; i < 4 && !(stock(&s) && s.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(stock(&s) && s.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Stock / sizeof CSHARP_Stock[0]);
    PURR_CHECK(ticks == 24);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_CHECK(stock(&s));
        const csharp_Stock *c = &CSHARP_Stock[k - 1];
        PURR_CHECK(c->ticks == k);
        SAME(ticks);
        // The queue
        TWINS(taken, takenByHand);
        TWINS(next, nextByHand);
        TWINS(ordersHash, ordersHashByHand);
        TWINS(waiting, waitingByHand);
        TWINS(tookOne, tookOneByHand);
        // The stack
        TWINS(popped, poppedByHand);
        TWINS(top, topByHand);
        TWINS(undoHash, undoHashByHand);
        // The list: sorted, searched, cut, put back, added up, doubled, copied
        TWINS(place, placeByHand);
        TWINS(lastTwo, lastTwoByHand);
        TWINS(oneEarly, oneEarlyByHand);
        TWINS(firstBig, firstBigByHand);
        TWINS(lastBig, lastBigByHand);
        TWINS(cut, cutByHand);
        TWINS(gone, goneByHand);
        TWINS(itemsHash, itemsHashByHand);
        TWINS(total, totalByHand);
        TWINS(doubled, doubledByHand);
        TWINS(copied, copiedByHand);
        // The dictionary
        TWINS(added, addedByHand);
        TWINS(removed, removedByHand);
        TWINS(took, tookByHand);
        TWINS(hasPrice, hasPriceByHand);
        TWINS(hasTwo, hasTwoByHand);
        TWINS(keysHash, keysHashByHand);
        TWINS(valuesHash, valuesHashByHand);
        TWINS(keys, keysCountByHand);
        // The set
        TWINS(dropped, droppedByHand);
        TWINS(overlaps, overlapsByHand);
        TWINS(within, withinByHand);
        TWINS(same, sameByHand);
        TWINS(hasFour, hasFourByHand);
        TWINS(found, foundByHand);
        TWINS(seenHash, seenHashByHand);
        TWINS(fromList, fromListByHand);
        // A dictionary of lists, a list got or added with TryGetValue and added to after: the dictionary's own
        TWINS(grouped, groupedByHand);
        TWINS(groupsMade, groupsMadeByHand);
        TWINS(tallied, talliedByHand);
        // One made from another with more in its braces
        TWINS(both, bothByHand);
        TWINS(answered, answeredByHand);
        TWINS(placed, placedByHand);
        TWINS(bothSeen, bothSeenByHand);
        TWINS(bothItems, bothItemsByHand);
        TWINS(bothPrices, bothPricesByHand);
        TWINS(pathHash, pathHashByHand);
        TWINS(stayed, stayedByHand);
    }
    purr_world_free(&world);
}
