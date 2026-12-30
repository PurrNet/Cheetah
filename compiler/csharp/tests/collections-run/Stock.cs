// .NET's collections as a simulated class keeps them: a queue of orders taken in turn, a stack of steps to undo, a
// list sorted, searched and cut, a dictionary of prices and a set of what was seen, with the methods C# has for each
// (TryDequeue, TryPeek, TryPop, ToArray, Sort, BinarySearch, IndexOf and LastIndexOf of a part, FindIndex,
// FindLastIndex, GetRange, RemoveRange, RemoveAll and what it took, InsertRange, Reverse of a part, ForEach,
// ConvertAll, CopyTo, TryAdd, Remove with the value, ContainsValue, Keys and Values, RemoveWhere, Overlaps,
// IsSubsetOf, SetEquals, IntersectWith, SymmetricExceptWith, TryGetValue, a list made of a set and a set of a list,
// and one made from another with more in its braces).
// Each answer is worked out a second time in the same tick by hand, in loops over a plain list (the fields that end
// in `ByHand`). compiler/tests/e2e/collections_run_test.c holds every public field, tick by tick, to what C# itself
// gives for this file (collections-run.csharp.expected, which purr-cs writes by running it as plain C#), and each
// answer to its twin by hand.

using System.Collections.Generic;
using PurrNet.Cheetah;

public class Stock : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Count()
    {
        ticks++;
    }

    // A list's elements in order as one number, by hand
    static int Hash(List<int> values)
    {
        int h = 17;
        foreach (var v in values)
            h = (h * 31 + v + 1000) % 1000003;
        return h;
    }

    static int HashArray(int[] values)
    {
        int h = 17;
        for (int i = 0; i < values.Length; i++)
            h = (h * 31 + values[i] + 1000) % 1000003;
        return h;
    }

    // A list sorted from the least, by hand: the caller's list, which the method changes as C# does
    static void SortByHand(List<int> values)
    {
        for (int i = 1; i < values.Count; i++)
        {
            int v = values[i];
            int j = i - 1;
            while (j >= 0 && values[j] > v)
            {
                values[j + 1] = values[j];
                j--;
            }
            values[j + 1] = v;
        }
    }

    // The place of one equal to `wanted` in a sorted list, halving as .NET does, or -(where it would go) - 1
    static int SearchByHand(List<int> values, int wanted)
    {
        int low = 0, high = values.Count - 1;
        while (low <= high)
        {
            int middle = low + (high - low) / 2;
            if (values[middle] == wanted)
                return middle;
            if (values[middle] < wanted)
                low = middle + 1;
            else
                high = middle - 1;
        }
        return -low - 1;
    }

    static int IndexByHand(List<int> values, int wanted)
    {
        for (int i = 0; i < values.Count; i++)
            if (values[i] == wanted)
                return i;
        return -1;
    }

    // A queue of orders: two come in each tick and one or three go out while there are any (TryDequeue), what is
    // next looked at (TryPeek), and what waits as an array, first to last (ToArray)
    public Queue<int> orders = new Queue<int>();
    public List<int> ordersByHand = new List<int>();
    public int taken, takenByHand, next, nextByHand, ordersHash, ordersHashByHand, waiting, waitingByHand;
    public bool tookOne, tookOneByHand;

    [Simulate]
    void Orders()
    {
        int leave = ticks % 2 == 0 ? 3 : 1;
        orders.Enqueue(ticks * 3 % 11);
        orders.Enqueue(ticks * 5 % 7);
        taken = 0;
        for (int i = 0; i < leave; i++)
            if (orders.TryDequeue(out var order))
                taken += order;
        // Every fifth tick, all of them, the way C# writes it
        if (ticks % 5 == 0)
            while (orders.TryDequeue(out var rest))
                taken += rest;
        tookOne = orders.TryPeek(out next);
        ordersHash = HashArray(orders.ToArray());
        waiting = orders.Count;

        ordersByHand.Add(ticks * 3 % 11);
        ordersByHand.Add(ticks * 5 % 7);
        takenByHand = 0;
        for (int i = 0; i < leave && ordersByHand.Count > 0; i++)
        {
            takenByHand += ordersByHand[0];
            ordersByHand.RemoveAt(0);
        }
        if (ticks % 5 == 0)
            while (ordersByHand.Count > 0)
            {
                takenByHand += ordersByHand[0];
                ordersByHand.RemoveAt(0);
            }
        tookOneByHand = ordersByHand.Count > 0;
        nextByHand = ordersByHand.Count > 0 ? ordersByHand[0] : 0;
        ordersHashByHand = Hash(ordersByHand);
        waitingByHand = ordersByHand.Count;
    }

    // A stack of steps: one or three pushed each tick, one popped on odd ticks while more than two are left, all of
    // them every seventh tick (TryPop), the top looked at (TryPeek), and the stack as an array, top first (ToArray)
    public Stack<int> undo = new Stack<int>();
    public List<int> undoByHand = new List<int>();
    public int popped, poppedByHand, top, topByHand, undoHash, undoHashByHand;

    [Simulate]
    void Undo()
    {
        undo.Push(ticks % 9);
        if (ticks % 3 == 0)
        {
            undo.Push(ticks % 4);
            undo.Push(ticks % 5);
        }
        popped = 0;
        if (ticks % 2 == 1 && undo.Count > 2)
            if (undo.TryPop(out var step))
                popped += step;
        if (ticks % 7 == 0)
            while (undo.TryPop(out var gone))
                popped += gone;
        if (!undo.TryPeek(out top))
            top = -1;
        undoHash = HashArray(undo.ToArray());

        undoByHand.Add(ticks % 9);
        if (ticks % 3 == 0)
        {
            undoByHand.Add(ticks % 4);
            undoByHand.Add(ticks % 5);
        }
        poppedByHand = 0;
        if (ticks % 2 == 1 && undoByHand.Count > 2)
        {
            poppedByHand += undoByHand[undoByHand.Count - 1];
            undoByHand.RemoveAt(undoByHand.Count - 1);
        }
        if (ticks % 7 == 0)
            while (undoByHand.Count > 0)
            {
                poppedByHand += undoByHand[undoByHand.Count - 1];
                undoByHand.RemoveAt(undoByHand.Count - 1);
            }
        topByHand = undoByHand.Count > 0 ? undoByHand[undoByHand.Count - 1] : -1;
        var topFirst = new List<int>();
        for (int i = undoByHand.Count - 1; i >= 0; i--)
            topFirst.Add(undoByHand[i]);
        undoHashByHand = Hash(topFirst);
    }

    // A list: three come in each tick and it is sorted (Sort); searched for a 3 (BinarySearch), the last 2
    // (LastIndexOf), a 1 among the first four (IndexOf of a part), the first over 6 from the second on and the last
    // over 6 (FindIndex, FindLastIndex); the middle two cut out once there are more than eight (GetRange,
    // RemoveRange), the ones over 10 taken out with how many (RemoveAll), two put back at the front and the first
    // three turned round (InsertRange, Reverse of a part); added up (ForEach), doubled (ConvertAll) and copied (CopyTo)
    public List<int> items = new List<int>();
    public List<int> itemsByHand = new List<int>();
    public int place, placeByHand, lastTwo, lastTwoByHand, oneEarly, oneEarlyByHand, firstBig, firstBigByHand;
    public int lastBig, lastBigByHand, cut, cutByHand, gone, goneByHand, itemsHash, itemsHashByHand;
    public int total, totalByHand, doubled, doubledByHand, copied, copiedByHand;

    [Simulate]
    void Items()
    {
        items.Add(ticks * 7 % 13);
        items.Add(ticks * 3 % 5);
        items.Add(ticks % 4);
        items.Sort();
        place = items.BinarySearch(3);
        lastTwo = items.LastIndexOf(2);
        oneEarly = items.IndexOf(1, 0, items.Count < 4 ? items.Count : 4);
        firstBig = items.FindIndex(1, x => x > 6);
        lastBig = items.FindLastIndex(x => x > 6);
        cut = 0;
        if (items.Count > 8)
        {
            var middle = items.GetRange(items.Count / 2 - 1, 2);
            cut = middle[0] * 100 + middle[1];
            items.RemoveRange(items.Count / 2 - 1, 2);
        }
        gone = items.RemoveAll(x => x > 10);
        if (ticks % 4 == 0)
        {
            items.InsertRange(0, new List<int> { 9, 8 });
            items.Reverse(0, 3);
        }
        itemsHash = Hash(items);
        total = 0;
        items.ForEach(x => total += x);
        doubled = Hash(items.ConvertAll(x => x * 2)); // expect: PCS0916
        var copy = new int[items.Count + 1];
        items.CopyTo(copy, 1);
        copied = HashArray(copy);

        itemsByHand.Add(ticks * 7 % 13);
        itemsByHand.Add(ticks * 3 % 5);
        itemsByHand.Add(ticks % 4);
        SortByHand(itemsByHand);
        placeByHand = SearchByHand(itemsByHand, 3);
        lastTwoByHand = -1;
        for (int i = itemsByHand.Count - 1; i >= 0 && lastTwoByHand < 0; i--)
            if (itemsByHand[i] == 2)
                lastTwoByHand = i;
        oneEarlyByHand = -1;
        for (int i = 0; i < itemsByHand.Count && i < 4 && oneEarlyByHand < 0; i++)
            if (itemsByHand[i] == 1)
                oneEarlyByHand = i;
        firstBigByHand = -1;
        for (int i = 1; i < itemsByHand.Count && firstBigByHand < 0; i++)
            if (itemsByHand[i] > 6)
                firstBigByHand = i;
        lastBigByHand = -1;
        for (int i = itemsByHand.Count - 1; i >= 0 && lastBigByHand < 0; i--)
            if (itemsByHand[i] > 6)
                lastBigByHand = i;
        cutByHand = 0;
        if (itemsByHand.Count > 8)
        {
            int at = itemsByHand.Count / 2 - 1;
            cutByHand = itemsByHand[at] * 100 + itemsByHand[at + 1];
            itemsByHand.RemoveAt(at);
            itemsByHand.RemoveAt(at);
        }
        goneByHand = 0;
        for (int i = itemsByHand.Count - 1; i >= 0; i--)
            if (itemsByHand[i] > 10)
            {
                itemsByHand.RemoveAt(i);
                goneByHand++;
            }
        if (ticks % 4 == 0)
        {
            itemsByHand.Insert(0, 8);
            itemsByHand.Insert(0, 9);
            int first = itemsByHand[0];
            itemsByHand[0] = itemsByHand[2];
            itemsByHand[2] = first;
        }
        itemsHashByHand = Hash(itemsByHand);
        totalByHand = 0;
        foreach (var x in itemsByHand)
            totalByHand += x;
        var twice = new List<int>();
        foreach (var x in itemsByHand)
            twice.Add(x * 2);
        doubledByHand = Hash(twice);
        var shifted = new List<int> { 0 };
        foreach (var x in itemsByHand)
            shifted.Add(x);
        copiedByHand = Hash(shifted);
    }

    // A dictionary of prices: three offered each tick and kept where the key is new (TryAdd, and how many),
    // one taken out with its price (Remove with the value), asked whether a price is three more than the tick (ContainsValue), and its keys
    // and values as lists (Keys, Values), sorted, since .NET says nothing of a dictionary's order
    public Dictionary<int, int> prices = new Dictionary<int, int>();
    public List<int> keysByHand = new List<int>();
    public List<int> valuesByHand = new List<int>();
    public int added, addedByHand, removed, removedByHand, keysHash, keysHashByHand, valuesHash, valuesHashByHand;
    public int keys, keysCountByHand;
    public bool took, tookByHand, hasPrice, hasPriceByHand, hasTwo, hasTwoByHand;

    [Simulate]
    void Prices()
    {
        added = 0;
        for (int k = 0; k < 3; k++)
            if (prices.TryAdd((ticks + k) % 6, ticks * 2 + k))
                added++;
        took = prices.Remove(ticks % 9, out removed);
        hasPrice = prices.ContainsValue(ticks + 3);
        hasTwo = prices.Keys.Contains(2);
        var keyList = new List<int>(prices.Keys);
        keyList.Sort();
        keysHash = Hash(keyList);
        var valueList = new List<int>(prices.Values);
        valueList.Sort();
        valuesHash = Hash(valueList);
        keys = prices.Keys.Count;

        addedByHand = 0;
        for (int k = 0; k < 3; k++)
            if (IndexByHand(keysByHand, (ticks + k) % 6) < 0)
            {
                keysByHand.Add((ticks + k) % 6);
                valuesByHand.Add(ticks * 2 + k);
                addedByHand++;
            }
        int at = IndexByHand(keysByHand, ticks % 9);
        tookByHand = at >= 0;
        removedByHand = 0;
        if (at >= 0)
        {
            removedByHand = valuesByHand[at];
            keysByHand.RemoveAt(at);
            valuesByHand.RemoveAt(at);
        }
        hasPriceByHand = IndexByHand(valuesByHand, ticks + 3) >= 0;
        hasTwoByHand = IndexByHand(keysByHand, 2) >= 0;
        var sortedKeys = new List<int>();
        foreach (var key in keysByHand)
            sortedKeys.Add(key);
        SortByHand(sortedKeys);
        keysHashByHand = Hash(sortedKeys);
        var sortedValues = new List<int>();
        foreach (var value in valuesByHand)
            sortedValues.Add(value);
        SortByHand(sortedValues);
        valuesHashByHand = Hash(sortedValues);
        keysCountByHand = keysByHand.Count;
    }

    // A set of what was seen: two each tick, those equal to the tick's own number taken out with how many
    // (RemoveWhere), held up to a few recent ones (Overlaps, IsSubsetOf), which are held up to another few (SetEquals), changed by them every fifth tick
    // (SymmetricExceptWith) and by the list every sixth (IntersectWith), looked up (TryGetValue), and listed, sorted
    public HashSet<int> seen = new HashSet<int>();
    public List<int> seenByHand = new List<int>();
    public int dropped, droppedByHand, seenHash, seenHashByHand, found, foundByHand, fromList, fromListByHand;
    public bool overlaps, overlapsByHand, within, withinByHand, same, sameByHand, hasFour, hasFourByHand;

    [Simulate]
    void Seen()
    {
        seen.Add(ticks % 10);
        seen.Add(ticks * 3 % 10);
        dropped = seen.RemoveWhere(x => x == ticks % 4);
        var recent = new HashSet<int> { ticks % 10, (ticks + 1) % 10, 5 };
        overlaps = seen.Overlaps(recent);
        within = recent.IsSubsetOf(seen);
        if (ticks % 5 == 0)
            seen.SymmetricExceptWith(recent);
        if (ticks % 6 == 0)
            seen.IntersectWith(items);
        var again = new HashSet<int> { 5, ticks % 10 };
        if (ticks % 3 != 0)
            again.Add((ticks + 1) % 10);
        same = recent.SetEquals(again);
        hasFour = seen.TryGetValue(4, out found);
        var listed = new List<int>(seen);
        listed.Sort();
        seenHash = Hash(listed);
        fromList = new HashSet<int>(items).Count;

        if (IndexByHand(seenByHand, ticks % 10) < 0)
            seenByHand.Add(ticks % 10);
        if (IndexByHand(seenByHand, ticks * 3 % 10) < 0)
            seenByHand.Add(ticks * 3 % 10);
        droppedByHand = 0;
        for (int i = seenByHand.Count - 1; i >= 0; i--)
            if (seenByHand[i] == ticks % 4)
            {
                seenByHand.RemoveAt(i);
                droppedByHand++;
            }
        var recentByHand = new List<int>();
        foreach (var r in new List<int> { ticks % 10, (ticks + 1) % 10, 5 })
            if (IndexByHand(recentByHand, r) < 0)
                recentByHand.Add(r);
        overlapsByHand = false;
        withinByHand = true;
        foreach (var r in recentByHand)
        {
            if (IndexByHand(seenByHand, r) >= 0)
                overlapsByHand = true;
            else
                withinByHand = false;
        }
        if (ticks % 5 == 0)
            foreach (var r in recentByHand)
            {
                int at = IndexByHand(seenByHand, r);
                if (at >= 0)
                    seenByHand.RemoveAt(at);
                else
                    seenByHand.Add(r);
            }
        if (ticks % 6 == 0)
            for (int i = seenByHand.Count - 1; i >= 0; i--)
                if (IndexByHand(itemsByHand, seenByHand[i]) < 0)
                    seenByHand.RemoveAt(i);
        var againByHand = new List<int> { 5 };
        if (IndexByHand(againByHand, ticks % 10) < 0)
            againByHand.Add(ticks % 10);
        if (ticks % 3 != 0 && IndexByHand(againByHand, (ticks + 1) % 10) < 0)
            againByHand.Add((ticks + 1) % 10);
        sameByHand = againByHand.Count == recentByHand.Count;
        foreach (var r in recentByHand)
            if (IndexByHand(againByHand, r) < 0)
                sameByHand = false;
        hasFourByHand = IndexByHand(seenByHand, 4) >= 0;
        foundByHand = hasFourByHand ? 4 : 0;
        var sortedSeen = new List<int>();
        foreach (var s in seenByHand)
            sortedSeen.Add(s);
        SortByHand(sortedSeen);
        seenHashByHand = Hash(sortedSeen);
        var distinct = new List<int>();
        foreach (var x in itemsByHand)
            if (IndexByHand(distinct, x) < 0)
                distinct.Add(x);
        fromListByHand = distinct.Count;
    }

    // Lists kept by a key, each made where its key is first met: taken out with `TryGetValue`, whose `out` local is
    // made a new list and put in when there is none, and added to after; and another got where it is there and added
    // to. In C# the list is the dictionary's own, and in the simulation the local names the dictionary's place
    // (`groups[key]`). A count got the same way is a copy in both, changed and put back (an `out mut`).
    public Dictionary<int, List<int>> groups = new Dictionary<int, List<int>>();
    public List<int> groupKeysByHand = new List<int>();
    public List<int> groupCountsByHand = new List<int>();
    public int grouped, groupedByHand, groupsMade, groupsMadeByHand;
    public Dictionary<int, int> tally = new Dictionary<int, int>();
    public List<int> tallyByHand = new List<int> { 0, 0, 0, 0, 0 };
    public int tallied, talliedByHand;

    [Simulate]
    void Group()
    {
        int key = ticks * 7 % 5;
        if (!groups.TryGetValue(key, out List<int> group))
        {
            group = new List<int>();
            groups[key] = group;
            groupsMade++;
        }
        group.Add(ticks);
        if (groups.TryGetValue((key + 1) % 5, out var next))
            next.Add(-ticks);
        grouped = groups[key].Count;
        if (!tally.TryGetValue(key, out int count))
            count = 0;
        count += 2;
        tally[key] = count;
        tallied = tally[key];

        int at = IndexByHand(groupKeysByHand, key);
        if (at < 0)
        {
            groupKeysByHand.Add(key);
            groupCountsByHand.Add(0);
            at = groupKeysByHand.Count - 1;
            groupsMadeByHand++;
        }
        groupCountsByHand[at] = groupCountsByHand[at] + 1;
        int there = IndexByHand(groupKeysByHand, (key + 1) % 5);
        if (there >= 0)
            groupCountsByHand[there] = groupCountsByHand[there] + 1;
        groupedByHand = groupCountsByHand[at];
        tallyByHand[key] = tallyByHand[key] + 2;
        talliedByHand = tallyByHand[key];
    }

    // One made from another with more in its braces holds both (`new List<int>(items) { 7 }`): of its own kind and of
    // another, as a local, an answer, an argument and in its own place, and what it was made from stays as it was
    public List<int> path = new List<int> { 1 };
    public List<int> pathByHand = new List<int> { 1 };
    public int both, bothByHand, answered, answeredByHand, bothSeen, bothSeenByHand, bothItems, bothItemsByHand;
    public int bothPrices, bothPricesByHand, pathHash, pathHashByHand, stayed, stayedByHand, placed, placedByHand;

    List<int> ItemsAnd(int last) => new List<int>(items) { last };

    [Simulate]
    void Both()
    {
        both = Hash(new List<int>(items) { ticks, 7 });
        List<int> answer = new(ItemsAnd(ticks)) { -1 };
        answered = Hash(answer);
        var set = new HashSet<int>(seen) { ticks % 10, 77 };
        var listed = new List<int>(set) { 78 };
        listed.Sort();
        bothSeen = Hash(listed);
        bothItems = new HashSet<int>(items) { 77, 3 }.Count;
        var dearer = new Dictionary<int, int>(prices) { [2] = ticks, [99] = 5 };
        var more = new Dictionary<int, int>(dearer) { { 97, 1 }, { 98, 2 } };
        bothPrices = more.Count * 100 + more.GetValueOrDefault(2) + more.GetValueOrDefault(99) + more.GetValueOrDefault(98);
        path = new List<int>(path) { ticks % 5 };
        if (path.Count > 6)
            path = new List<int> { 1 };
        pathHash = Hash(path);
        stayed = items.Count * 10000 + seen.Count * 100 + prices.Count;
        // (what it is made from is written in place)
        placed = Hash(new List<int>(new[] { 1, ticks }) { 7 }) % 1000 * 100
            + new HashSet<int>(new[] { 1, ticks % 5 }).Count * 10 + new HashSet<int>(new List<int> { 1, ticks % 5 }) { 2 }.Count
            + new Dictionary<int, int>(new Dictionary<int, int> { [1] = ticks }) { [2] = 3 }.Count * 1000000;

        var bothList = new List<int>();
        foreach (var x in itemsByHand)
            bothList.Add(x);
        bothList.Add(ticks);
        var answerList = new List<int>();
        foreach (var x in bothList)
            answerList.Add(x);
        answerList.Add(-1);
        bothList.Add(7);
        bothByHand = Hash(bothList);
        answeredByHand = Hash(answerList);
        var seenList = new List<int>();
        foreach (var x in seenByHand)
            seenList.Add(x);
        if (IndexByHand(seenList, ticks % 10) < 0)
            seenList.Add(ticks % 10);
        SortByHand(seenList);
        seenList.Add(77);
        seenList.Add(78);
        bothSeenByHand = Hash(seenList);
        var distinct = new List<int>();
        foreach (var x in itemsByHand)
            if (IndexByHand(distinct, x) < 0)
                distinct.Add(x);
        bothItemsByHand = distinct.Count + (IndexByHand(distinct, 77) < 0 ? 1 : 0) + (IndexByHand(distinct, 3) < 0 ? 1 : 0);
        bothPricesByHand = (keysByHand.Count + (IndexByHand(keysByHand, 2) < 0 ? 1 : 0) + 3) * 100 + ticks + 5 + 2;
        pathByHand.Add(ticks % 5);
        if (pathByHand.Count > 6)
        {
            pathByHand.Clear();
            pathByHand.Add(1);
        }
        pathHashByHand = Hash(pathByHand);
        stayedByHand = itemsByHand.Count * 10000 + seenByHand.Count * 100 + keysByHand.Count;
        var placedList = new List<int>();
        placedList.Add(1);
        placedList.Add(ticks);
        placedList.Add(7);
        int least = ticks % 5 == 1 ? 1 : 2;
        placedByHand = Hash(placedList) % 1000 * 100 + least * 10 + (ticks % 5 == 2 ? 2 : least + 1) + 2 * 1000000;
    }
}
