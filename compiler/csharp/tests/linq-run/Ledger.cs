// LINQ as a simulated class writes it, each chain one loop: every step the lowering writes (Where, Select, OrderBy,
// OrderByDescending, ThenBy, ThenByDescending, Take, Skip, TakeWhile, SkipWhile, Distinct, Reverse, Concat,
// AsEnumerable) and every end (Count, LongCount, Any, All, Contains, Sum, Average, Min, Max, First, FirstOrDefault,
// Last, LastOrDefault, Single, SingleOrDefault, ElementAt, ElementAtOrDefault, Aggregate in its three forms, ToList,
// ToArray, ToDictionary in its two, ToHashSet), over a list, an array, a queue, a stack, a set, a dictionary, its keys
// and values, and the whole numbers of Enumerable.Range; a `foreach` over a chain and AddRange of one. Ties are many
// (OrderBy keeps equal keys in their order, and ThenBy breaks them), and a float total is one a float would round
// where C#'s double does not. compiler/tests/e2e/linq_run_test.c holds every public field, tick by tick, to what C#
// itself gives for this file (linq-run.csharp.expected, which purr-cs writes by running it as plain C#).

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public struct Unit
{
    public int id;
    public int hp;
    public int team;
    public float reach;
}

public class Ledger : SimulatedIdentity
{
    public int ticks;
    public List<int> scores = new List<int>();
    public int[] marks = new int[6];
    public Queue<int> orders = new Queue<int>();
    public Stack<int> undo = new Stack<int>();
    public HashSet<int> seen = new HashSet<int>();
    public Dictionary<int, int> prices = new Dictionary<int, int>();
    public List<float> reaches = new List<float>();
    public List<float> wide = new List<float>();
    public List<double> weights = new List<double>();
    public List<long> sizes = new List<long>();
    public List<Unit> units = new List<Unit>();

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

    static int HashUnits(List<Unit> values)
    {
        int h = 17;
        foreach (var u in values)
            h = (h * 31 + u.id + 1000) % 1000003;
        return h;
    }

    [Simulate]
    void Fill()
    {
        ticks++;
        // Nine of a sequence that comes round every eleven: no two alike, a 0 among them now and then
        scores.Add(ticks * 7 % 11);
        if (scores.Count > 9)
            scores.RemoveAt(0);
        marks[ticks % 6] = ticks * 5 % 9;
        orders.Enqueue(ticks % 5);
        if (orders.Count > 4)
            orders.Dequeue();
        undo.Push(ticks * 3 % 7);
        if (ticks % 3 == 0)
            undo.Pop(); // expect: PCS0918
        seen.Add(ticks % 6 * 2);
        prices[ticks % 4] = ticks * 3;
        reaches.Add(0.1f * (ticks % 7));
        if (reaches.Count > 6)
            reaches.RemoveAt(0);
        // 2^24 and two ones: a float total rounds each one away, C#'s double keeps them
        wide.Clear();
        wide.Add(16777216f);
        wide.Add(1f);
        wide.Add(ticks % 2 == 0 ? 1f : 3f);
        weights.Add(ticks * 0.3);
        if (weights.Count > 5)
            weights.RemoveAt(0);
        sizes.Add(ticks * 1000000007L);
        if (sizes.Count > 4)
            sizes.RemoveAt(0);
        units.Add(new Unit { id = ticks, hp = ticks * 7 % 5, team = ticks % 3, reach = 0.5f * (ticks % 4) });
        if (units.Count > 7)
            units.RemoveAt(0);
    }

    // ---- Steps ----

    public int whereCount, selected, taken, takenAll, takenNone, skipped, takeWhile, skipWhile, distinct, distinctSum;
    public int reversedFirst, reversedHash, pageHash, joined, joinedTake, rangeSum, rangeFrom, queueFirst, queueHash;
    public int stackHash, stackReversed, queueReversed;
    public bool joinedAny;
    public int joinedThree, joinedThreeTake, joinedThreeFirst;

    [Simulate]
    void Steps()
    {
        whereCount = scores.Where(s => s > 4).Count();
        selected = scores.Select(s => s * 3).Where(t => t % 2 == 0).Sum();
        taken = scores.Take(3).Sum();
        takenAll = scores.Take(100).Count();
        takenNone = scores.Take(-2).Count();
        skipped = scores.Skip(4).Sum();
        takeWhile = scores.TakeWhile(s => s != 0).Count();
        skipWhile = scores.SkipWhile(s => s < 8).Sum();
        distinct = marks.Distinct().Count();
        distinctSum = scores.Select(s => s % 4).Distinct().Sum();
        reversedFirst = scores.AsEnumerable().Reverse().First();
        reversedHash = Hash(scores.AsEnumerable().Reverse().Where(s => s > 2).ToList()); // expect: PCS0916
        pageHash = Hash(scores.Skip(2).Take(3).ToList()); // expect: PCS0916
        joined = scores.Concat(marks).Count(s => s > 3);
        joinedTake = scores.Concat(marks).Take(11).Sum();
        joinedAny = scores.Concat(marks).Any(s => s == 8);
        // ...and more than two, a part of them made a list where it is joined
        joinedThree = scores.Concat(marks).Concat(scores).Count(s => s > 3);
        joinedThreeTake = scores.Concat(marks).Concat(new int[] { ticks, 7 }).Concat(marks).Skip(3).Take(scores.Count + 9).Sum();
        joinedThreeFirst = scores.Where(s => s > 100).ToList().Concat(marks.Where(s => s > 6).ToList()).Concat(scores).FirstOrDefault(s => s % 2 == 1); // expect: PCS0916
        rangeSum = Enumerable.Range(0, ticks % 5).Sum();
        rangeFrom = Enumerable.Range(ticks, 3).Select(i => i * i).Sum();
        queueFirst = orders.Where(o => o > 1).FirstOrDefault();
        queueHash = Hash(orders.Select(o => o * 2).ToList()); // expect: PCS0916
        stackHash = Hash(undo.Take(3).ToList()); // expect: PCS0916
        stackReversed = Hash(undo.Reverse().ToList()); // expect: PCS0916
        queueReversed = orders.Reverse().First();
    }

    // ---- Ends ----

    public bool any, all, contains;
    public int count, sumInt, min, max, first, firstOrDefault, last, lastOrDefault, single, singleOrDefault;
    public int elementAt, elementAtFiltered, elementAtOrDefault, byKeyCount, byValueLast, uniqueCount, fold, folded, foldedResult;
    public int toArray;
    public bool byKeyHas;
    public long longCount, sumLong;
    public float sumFloat, sumFloatWide, averageFloat;
    public double sumDouble, average, averageDouble, averageLong;

    [Simulate]
    void Ends()
    {
        any = scores.Any(s => s > 9);
        all = scores.All(s => s >= 0);
        count = scores.Count(s => s % 3 == 0);
        longCount = scores.LongCount(s => s > 2);
        sumInt = scores.Sum();
        sumFloat = reaches.Sum();
        sumFloatWide = wide.Sum();
        sumDouble = weights.Sum();
        sumLong = sizes.Sum();
        min = scores.Min();
        max = scores.Max(s => s * 2);
        average = scores.Average();
        averageFloat = reaches.Average();
        averageDouble = weights.Average(w => w * 2);
        averageLong = sizes.Average();
        first = scores.First(s => s > 5);
        firstOrDefault = scores.FirstOrDefault(s => s > 100);
        last = scores.Last();
        lastOrDefault = scores.LastOrDefault(s => s < 3);
        single = scores.Single(s => s == scores[0]);
        singleOrDefault = scores.SingleOrDefault(s => s > 100);
        contains = scores.Contains(5);
        elementAt = scores.ElementAt(scores.Count - 1);
        elementAtFiltered = scores.Where(s => s > 1).ElementAt(0);
        elementAtOrDefault = scores.Where(s => s > 1).ElementAtOrDefault(5);
        var byKey = scores.ToDictionary(s => s);
        byKeyCount = byKey.Count;
        byKeyHas = byKey.ContainsKey(3);
        var byValue = units.ToDictionary(u => u.id, u => u.hp);
        byValueLast = byValue[ticks]; // expect: PCS0918
        var unique = scores.Select(s => s % 3).ToHashSet();
        uniqueCount = unique.Count;
        fold = scores.Aggregate((a, b) => a * 2 + b);
        folded = scores.Aggregate(100, (total, s) => total - s);
        foldedResult = scores.Aggregate(0, (total, s) => total + s, total => total * 10);
        toArray = HashArray(scores.Where(s => s > 3).ToArray()); // expect: PCS0916
    }

    // ---- Sorted ----

    public int nearest, nearestTie, lastTie, downTie, firstAfterSort, sortedHash, sortedScores;

    [Simulate]
    void Sorted()
    {
        nearest = units.OrderBy(u => u.reach).First().id;
        nearestTie = units.OrderBy(u => u.team).ThenBy(u => u.hp).First().id;
        lastTie = units.OrderBy(u => u.team).ThenByDescending(u => u.hp).Last().id;
        downTie = units.OrderByDescending(u => u.hp).ThenBy(u => u.team).FirstOrDefault().id;
        firstAfterSort = units.OrderBy(u => u.hp).First(u => u.team == 1).id;
        sortedHash = HashUnits(units.OrderBy(u => u.team).ThenByDescending(u => u.reach).ToList()); // expect: PCS0916
        sortedScores = Hash(scores.OrderByDescending(s => s % 4).ThenBy(s => s).ToList()); // expect: PCS0916
    }

    // ---- Loops ----

    public int takeLoop, reverseLoop, rangeLoop, queueLoop, joinLoop, addedHash, removedHash, keysSum, valuesMax, entries, seenAbove;

    [Simulate]
    void Loops()
    {
        takeLoop = 0;
        foreach (var s in scores.Take(4))
            takeLoop = takeLoop * 3 + s;
        reverseLoop = 0;
        foreach (var s in scores.AsEnumerable().Reverse())
            reverseLoop = reverseLoop * 3 % 100003 + s;
        rangeLoop = 0;
        foreach (var i in Enumerable.Range(1, 4))
            rangeLoop += i * ticks;
        queueLoop = 0;
        foreach (var o in orders.Skip(1))
            queueLoop = queueLoop * 5 + o;
        joinLoop = 0;
        foreach (var s in scores.Concat(marks)) // expect: PCS0916
            joinLoop = joinLoop * 7 % 100003 + s;
        var more = new List<int>();
        more.AddRange(Enumerable.Range(0, 3));
        more.AddRange(scores.Where(s => s > 6).Take(2));
        addedHash = Hash(more);
        // `Reverse` goes through the list as it was when the loop started, as C#'s does, while the loop changes it
        var copy = new List<int>(scores);
        foreach (var s in copy.AsEnumerable().Reverse())
            if (s % 2 == 0)
                copy.Remove(s);
        removedHash = Hash(copy);
        keysSum = prices.Keys.Where(k => k > 0).Sum();
        valuesMax = prices.Values.Max();
        entries = prices.Count(p => p.Value > 5);
        seenAbove = seen.Where(x => x > 2).Count();
    }
}
