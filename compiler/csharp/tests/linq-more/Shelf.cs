// LINQ's rest as a simulated class writes it, beside ../linq-run: text in order (OrderBy and ThenBy by a string at a
// list's end and at a best row's, Min and Max of text, CompareTo, string.Compare and string.CompareOrdinal, case
// ignored, a comparer of text, a list of text sorted and a sort's comparison of text); MinBy and MaxBy; queries
// (`from ... where ... orderby ... let ... select ... into ...`); a sort with more steps after it. compiler/tests/e2e/
// linq_more_run_test.c holds every public field, tick by tick, to what C# itself gives for this file
// (linq-more.csharp.expected, which purr-cs writes by running it as plain C#).
//
// The simulation orders text ordinally (by code point), where C#'s CompareTo, string.Compare, OrderBy and List.Sort
// of text follow the machine's language: where C# is told the culture's order, the words here are small letters
// alone, which both orders agree on; where it is told an ordinal one, they have capitals and signs too.

using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public enum Kind
{
    Tool,
    Food,
    Gem,
}

public struct Item
{
    public int id;
    public Kind kind;
    public string name;
    public int weight;
    public string tag;
}

public struct Line
{
    public int id;
    public int weight;
    public string name;
}

public struct Pair
{
    public Line line;
    public int count;
}

public class Shelf : SimulatedIdentity
{
    public int ticks;
    public List<Item> items = new List<Item>();
    public List<string> names = new List<string>();
    public List<string> mixed = new List<string>();

    // Small letters alone, a word that starts another among them, and one word twice
    static string Word(int k)
    {
        switch (k % 9)
        {
            case 0: return "pear";
            case 1: return "apple";
            case 2: return "fig";
            case 3: return "app";
            case 4: return "plum";
            case 5: return "apples";
            case 6: return "kiwi";
            case 7: return "fig";
            default: return "melon";
        }
    }

    // Capitals, small letters and a sign that comes between them in ASCII, for the orders said to be ordinal
    static string Mixed(int k)
    {
        switch (k % 7)
        {
            case 0: return "Zebra";
            case 1: return "apple";
            case 2: return "Apple";
            case 3: return "_under";
            case 4: return "banana";
            case 5: return "Banana";
            default: return "zoo";
        }
    }

    // A list's texts in order as one number, by hand
    static int HashNames(List<string> values)
    {
        int h = 17;
        foreach (var v in values)
            h = (h * 31 + v.Length * 7 + (v.Length > 0 ? v[0] : 0) + 1000) % 1000003;
        return h;
    }

    static int HashItems(List<Item> values)
    {
        int h = 17;
        foreach (var i in values)
            h = (h * 31 + i.id + 1000) % 1000003;
        return h;
    }

    static int HashInts(List<int> values)
    {
        int h = 17;
        foreach (var v in values)
            h = (h * 31 + v + 1000) % 1000003;
        return h;
    }

    static int Sign(int v) => v < 0 ? -1 : v > 0 ? 1 : 0;

    [Simulate]
    void Fill()
    {
        ticks++;
        names.Add(Word(ticks * 4));
        if (names.Count > 6)
            names.RemoveAt(0);
        mixed.Add(Mixed(ticks * 3));
        if (mixed.Count > 6)
            mixed.RemoveAt(0);
        items.Add(new Item { id = ticks, kind = (Kind)(ticks % 3), name = Word(ticks * 2), weight = ticks * 5 % 7, tag = ticks % 3 == 0 ? "odd" : "even" });
        if (items.Count > 7)
            items.RemoveAt(0);
    }

    // ---- An order by text ----

    public int sortedByKindThenName, firstByName, lastByName, firstByNameDown, thenByName, thenByNameLast;
    public int leastLength, leastFirst, greatestLength, greatestFirst, maxNameLength;
    public int compared, comparedStatic, comparedOrdinal, comparedIgnoringCase, comparedUnder, comparedCase, comparedCaseIgnored;
    public int ordinalSorted, ignoringCaseSorted, sortedNames, sortedDown, sortedByLength, sortedOrdinal, itemsByName, itemsByNameThenId;
    public int firstByTag, lastByTag, firstByTagDown, lastByTagDown, itemsByTag, itemsByTagDown;

    [Simulate]
    void Texts()
    {
        // An inventory's sort: by kind, then by name, into a list
        sortedByKindThenName = HashItems(items.Where(i => i.weight > 0).OrderBy(i => i.kind).ThenBy(i => i.name).ToList()); // expect: PCS0916
        // The best row by a text key: the first of equal names, the last of them, the other way, and a tie's key
        firstByName = items.OrderBy(i => i.name).First().id;
        lastByName = items.OrderBy(i => i.name).Last().id;
        firstByNameDown = items.OrderByDescending(i => i.name).First().id;
        thenByName = items.OrderBy(i => i.kind).ThenBy(i => i.name).First().id;
        thenByNameLast = items.OrderBy(i => i.weight % 2).ThenByDescending(i => i.name).Last().id;
        // Equal text keys, most rows sharing one: First takes the first of them in the list, Last the last, either way
        firstByTag = items.OrderBy(i => i.tag).First().id;
        lastByTag = items.OrderBy(i => i.tag).Last().id;
        firstByTagDown = items.OrderByDescending(i => i.tag).First().id;
        lastByTagDown = items.OrderByDescending(i => i.tag).Last().id;
        // And a sort by them keeps equal keys in the list's order, as OrderBy does
        itemsByTag = HashItems(items.OrderBy(i => i.tag).ToList()); // expect: PCS0916
        itemsByTagDown = HashItems(items.OrderByDescending(i => i.tag).ToList()); // expect: PCS0916
        // The least and the greatest of text
        leastLength = names.Min().Length;
        leastFirst = names.Min()[0];
        greatestLength = names.Max().Length;
        greatestFirst = names.Max()[0];
        maxNameLength = items.Max(i => i.name).Length;
        // CompareTo, string.Compare and string.CompareOrdinal; case ignored, ASCII's letters in capitals
        compared = Sign(names[0].CompareTo(names[names.Count - 1]));
        comparedStatic = Sign(string.Compare(names[1 % names.Count], names[0]));
        comparedOrdinal = Sign(string.CompareOrdinal(mixed[0], mixed[mixed.Count - 1]));
        comparedIgnoringCase = Sign(string.Compare(mixed[0], mixed[mixed.Count - 1], StringComparison.OrdinalIgnoreCase));
        comparedUnder = Sign(string.Compare("_under", "apple", StringComparison.OrdinalIgnoreCase));
        comparedCase = Sign(string.Compare("Apple", "apple", StringComparison.Ordinal));
        comparedCaseIgnored = Sign(string.Compare("Apple", "apple", true));
        // Sorts of text: a comparer of text, a list's own Sort, and a comparison
        ordinalSorted = HashNames(mixed.OrderBy(m => m, StringComparer.Ordinal).ToList()); // expect: PCS0916
        ignoringCaseSorted = HashNames(mixed.OrderBy(m => m, StringComparer.OrdinalIgnoreCase).ToList()); // expect: PCS0916
        var copy = new List<string>(names);
        copy.Sort();
        sortedNames = HashNames(copy);
        copy.Sort((a, b) => b.CompareTo(a));
        sortedDown = HashNames(copy);
        copy.Sort((a, b) =>
        {
            if (a.Length != b.Length)
                return a.Length - b.Length;
            return string.CompareOrdinal(a, b);
        });
        sortedByLength = HashNames(copy);
        var other = new List<string>(mixed);
        other.Sort((a, b) => string.CompareOrdinal(a, b));
        sortedOrdinal = HashNames(other);
        // Equal names: the simulation's Sort keeps them in their order, as .NET's does for a list this short (its
        // insertion sort, under 17 elements); a comparison that breaks the tie says the order on any list
        var byName = new List<Item>(items);
        byName.Sort((a, b) => a.name.CompareTo(b.name));
        itemsByName = HashItems(byName);
        byName.Sort((a, b) => a.name != b.name ? a.name.CompareTo(b.name) : b.id.CompareTo(a.id));
        itemsByNameThenId = HashItems(byName);
    }

    // ---- MinBy, MaxBy, queries, and a sort with more steps after it ----

    public int leastByThree, greatestByThree, leastByTag, greatestByTag, greatestIgnoringCase, leastHeavy, longestName;
    public int queried, queriedFirst, queriedSum, queriedList, queriedNames, queriedLetSorted, queriedInto, queriedLooped;
    public int queriedChars, queriedFromChain, queriedThenCalls, queriedMax;
    public int stagedWhere, stagedSkip, stagedTake, stagedPlace, stagedTotal, stagedWhile, stagedDistinct;
    public int cultureSorted, cultureCompared;

    [Simulate]
    void Queries()
    {
        // MinBy and MaxBy: the first row of the least (greatest) key, many rows sharing it; by text; a comparer of
        // text; after a Where, and after a Select
        leastByThree = items.MinBy(i => i.weight % 3).id;
        greatestByThree = items.MaxBy(i => i.weight % 3).id;
        leastByTag = items.MinBy(i => i.tag).id;
        greatestByTag = items.MaxBy(i => i.tag).id;
        var loudest = mixed.MaxBy(m => m, StringComparer.OrdinalIgnoreCase);
        greatestIgnoringCase = loudest.Length * 1000 + loudest[0];
        leastHeavy = items.Where(i => i.weight > 0).MinBy(i => i.weight).id;
        longestName = items.Select(i => i.name).MaxBy(n => n.Length).Length;
        // A query is its calls: where, orderby with a second key, let, select, into, over text, over a chain
        queried = (from i in items where i.weight > 2 select i).Count();
        queriedFirst = (from i in items orderby i.name, i.id descending select i.id).First();
        queriedSum = (from i in items let w = i.weight * 2 where w > 4 select w + i.id).Sum();
        queriedList = HashInts((from i in items where i.kind != Kind.Gem orderby i.weight select i.id).ToList()); // expect: PCS0916
        queriedNames = HashNames((from n in names orderby n descending select n).ToList()); // expect: PCS0916
        queriedLetSorted = HashInts((from i in items let k = i.weight % 4 orderby k, i.id select i.id * 10 + k).ToList()); // expect: PCS0916
        queriedInto = (from i in items select i.weight * 3 into w where w > 6 select w).Sum();
        queriedLooped = 0;
        foreach (var id in from i in items orderby i.tag, i.weight descending select i.id) // expect: PCS0916
            queriedLooped = queriedLooped * 7 % 100003 + id;
        queriedChars = (from c in names[0] where c != 'p' select c).Count();
        queriedFromChain = (from i in items.Where(x => x.id % 2 == 0) select i.id).Sum();
        queriedThenCalls = (from i in items where i.weight > 0 select i).Select(i => i.id).Where(x => x > 2).Sum();
        queriedMax = (from i in items where i.weight > 1 select i.weight * 10 + i.id).Max();
        // A sort, then steps that read its order: a sorted list, then a loop over it
        stagedWhere = HashInts(items.OrderBy(i => i.weight).Where(i => i.id % 2 == 1).Select(i => i.id).ToList()); // expect: PCS0916
        stagedSkip = items.OrderBy(i => i.name).Skip(1).Select(i => i.id).FirstOrDefault(); // expect: PCS0916
        stagedTake = items.OrderByDescending(i => i.weight).Take(3).Sum(i => i.id); // expect: PCS0916
        stagedPlace = items.OrderBy(i => i.weight).ThenBy(i => i.id).ElementAt(items.Count / 2).id; // expect: PCS0916
        stagedTotal = items.OrderBy(i => i.id % 4).Aggregate(0, (t, i) => t * 3 % 10007 + i.id); // expect: PCS0916
        stagedWhile = items.OrderBy(i => i.weight).TakeWhile(i => i.weight < 4).Count(); // expect: PCS0916
        stagedDistinct = HashInts(items.OrderBy(i => i.name).Select(i => i.weight).Distinct().ToList()); // expect: PCS0916
        // A culture named is the ordinal order, said where it is named (small letters alone: both orders agree)
        cultureSorted = HashNames(names.OrderBy(n => n, StringComparer.InvariantCulture).ToList()); // expect: PCS0916 PCS0941
        cultureCompared = Sign(string.Compare(names[0], names[names.Count - 1], StringComparison.CurrentCulture)); // expect: PCS0941
    }

    // ---- The steps that said write the loops: SelectMany, Zip, Chunk, Append, Prepend, DefaultIfEmpty, Union,
    // Except, Intersect, Cast, OfType, SequenceEqual, GroupBy and Join ----

    public List<List<int>> bins = new List<List<int>>();
    public int flattened, flattenedFirst, flattenedPairs, flattenedQuery, flattenedLooped, flattenedTaken, flattenedFound, flattenedBroken;
    public int zipped, zippedPairs, chunked, chunkedLast, chunksLooped, appended, prepended, appendedFirst, prependedFirst, appendedFound;
    public int defaulted, defaultedSome, defaultedCount;
    public int united, unitedCount, excepted, intersected, exceptedSet, intersectedCount, unitedTwice, exceptedTwice, setTested, setKept, intersectedTwice, cast, ofType, sameAsCopy, sameAsOther, sameFloats, sameShorter;
    public int grouped, groupedKeys, groupedSums, groupedWhere, groupedSorted, groupedDict, groupedQuery, groupedBest, groupedLongest;
    public int groupedByFlag, groupedRows, groupedLooped, groupedLast, groupedTop, groupedKept, groupedMixed;
    public int joined, joinedQuery, joinedBins, addedMany, addedJoined, sortedByCalls;

    [Simulate]
    void Many()
    {
        // Bins of numbers, each its own list, made anew each tick: one may be empty
        bins.Clear();
        for (int b = 0; b < 3; b++)
        {
            var bin = new List<int>();
            for (int k = 0; k < (ticks + b) % 4; k++)
                bin.Add(ticks * 3 + b * 7 + k);
            bins.Add(bin);
        }
        // SelectMany: what each holds, in order; with what a pair gives; a query's second `from`; a `foreach` over it,
        // and one whose body breaks; Take after it; a search
        flattened = HashInts(bins.SelectMany(b => b).ToList()); // expect: PCS0916
        flattenedFirst = bins.SelectMany(b => b).Where(v => v % 2 == 0).FirstOrDefault();
        flattenedPairs = items.SelectMany(i => bins[i.id % 3], (i, v) => i.id * 100 + v).Sum();
        flattenedQuery = (from i in items from v in bins[i.id % 3] where v % 3 != 0 select v + i.weight).Sum();
        flattenedLooped = 0;
        foreach (var v in bins.SelectMany(b => b))
            flattenedLooped = flattenedLooped * 7 % 100003 + v;
        flattenedBroken = 0;
        foreach (var v in bins.SelectMany(b => b)) // expect: PCS0916
        {
            if (v > ticks * 3 + 8)
                break;
            flattenedBroken += v;
        }
        flattenedTaken = bins.SelectMany(b => b).Take(3).Sum();
        flattenedFound = bins.SelectMany(b => b).Any(v => v > ticks * 3 + 8) ? 1 : 0;
        // Zip: pairs by place, as far as the shorter goes; with what a pair gives, and as a tuple
        zipped = HashInts(items.Select(i => i.weight).Zip(names, (w, n) => w * 10 + n.Length).ToList()); // expect: PCS0916
        zippedPairs = items.Zip(names).Count(p => p.First.weight > p.Second.Length);
        // Chunk: parts of three, the last shorter; a `foreach` over them
        chunked = items.Chunk(3).Count();
        chunkedLast = items.Chunk(3).Last().Length;
        chunksLooped = 0;
        foreach (var part in items.Chunk(3)) // expect: PCS0916
            chunksLooped = chunksLooped * 7 % 100003 + part.Length * 10 + part[0].id;
        // Append and Prepend: one value more, at the end and at the start, and what reads it
        appended = HashInts(items.Select(i => i.id).Append(99).ToList()); // expect: PCS0916
        prepended = HashInts(items.Select(i => i.id).Prepend(-1).Where(v => v != 3).ToList()); // expect: PCS0916
        appendedFirst = items.Where(i => i.weight > 5).Select(i => i.id).Append(42).First();
        prependedFirst = items.Select(i => i.id).Prepend(7).Skip(1).First();
        appendedFound = items.Select(i => i.weight).Append(9).Count(w => w > 3);
        // DefaultIfEmpty: the default where none passes, the one given or the type's
        defaulted = items.Where(i => i.weight > 9).Select(i => i.id).DefaultIfEmpty(-5).Sum();
        defaultedSome = items.Where(i => i.weight > 2).Select(i => i.id).DefaultIfEmpty().Sum();
        defaultedCount = items.Where(i => i.id > ticks).Select(i => i.weight).DefaultIfEmpty().Count();
        // Union, Except and Intersect: each once, in the first's order, then the second's
        var evens = items.Where(i => i.id % 2 == 0).Select(i => i.weight * 2 % 7).ToList(); // expect: PCS0916
        var weights = items.Select(i => i.weight).ToList(); // expect: PCS0916
        united = HashInts(weights.Union(evens).ToList()); // expect: PCS0916
        unitedCount = names.Union(mixed).Count();
        excepted = HashInts(weights.Except(evens).ToList()); // expect: PCS0916
        intersected = HashInts(weights.Intersect(evens).ToList()); // expect: PCS0916
        var evenSet = new HashSet<int>(evens);
        exceptedSet = weights.Except(evenSet).Sum();
        intersectedCount = names.Intersect(mixed).Count();
        // ...of a list that has each weight twice
        var twice = weights.Concat(weights).ToList(); // expect: PCS0916
        unitedTwice = twice.Union(evens).Count();
        exceptedTwice = twice.Except(evens).Count();
        intersectedTwice = HashInts(twice.Intersect(weights).ToList()); // expect: PCS0916
        // ...where none comes twice (a set's own), or twice is no matter, the set is asked and not copied
        var heavy = new HashSet<int>(twice);
        setTested = heavy.Except(evenSet).Sum() * 7 + heavy.Intersect(evenSet).Count() + twice.Except(evenSet).Max() * 100
            + (twice.Intersect(evenSet).Any(w => w > 2) ? 1000 : 0) + twice.Distinct().Select(w => w * 3).Min() + heavy.Distinct().Count() * 10000
            + twice.Except(evenSet).FirstOrDefault() * 13 + twice.Intersect(evenSet).Where(w => w > 1).Sum() * 17 + twice.Distinct().Count() * 19;
        // ...and is copied where the loop changes it, and the values after a Select may be one twice
        setKept = twice.Select(w => w % 3).Except(evenSet).Count();
        foreach (var w in heavy.Except(evenSet))
        {
            evenSet.Add(w + 1);
            setKept = setKept * 31 % 100003 + w;
        }
        evenSet = heavy.Except(evenSet).ToHashSet();
        setKept = setKept * 31 % 100003 + evenSet.Count;
        // Cast and OfType of what the list holds
        cast = weights.Cast<int>().Sum();
        ofType = names.OfType<string>().Count(n => n.Length > 3);
        // SequenceEqual: the same in the same order, and the same number of them
        var copy = new List<int>(weights);
        sameAsCopy = weights.SequenceEqual(copy) ? 1 : 0;
        sameAsOther = weights.SequenceEqual(evens) ? 1 : 0;
        var halves = weights.Select(w => w * 0.5f).ToList(); // expect: PCS0916
        sameFloats = halves.Select(h => h).SequenceEqual(halves) ? 1 : 0;
        copy.RemoveAt(copy.Count - 1);
        sameShorter = weights.SequenceEqual(copy) ? 1 : 0;
        // GroupBy: the groups in the order their keys are first met, each group's rows in the order they came; a
        // `foreach` over them reading its key, count, total and first, and over a group
        grouped = 0;
        foreach (var g in items.GroupBy(i => i.kind))
        {
            grouped = grouped * 31 % 100003 + (int)g.Key * 1000 + g.Count() * 100 + g.Sum(i => i.weight) + g.First().id;
            foreach (var i in g)
                grouped = grouped * 3 % 100003 + i.id;
        }
        groupedKeys = HashInts(items.GroupBy(i => i.weight % 3).Select(g => g.Key).ToList()); // expect: PCS0916
        groupedSums = HashInts(items.GroupBy(i => i.kind).Select(g => g.Sum(i => i.weight) * 10 + g.Count()).ToList()); // expect: PCS0916
        groupedWhere = items.GroupBy(i => i.tag).Where(g => g.Count() > 1).Sum(g => g.Max(i => i.id));
        groupedSorted = HashInts(items.GroupBy(i => i.weight % 4).OrderByDescending(g => g.Key).ThenBy(g => g.Count()).Select(g => g.Count() * 10 + g.Key).ToList()); // expect: PCS0916
        var byKind = items.GroupBy(i => i.kind).ToDictionary(g => g.Key, g => g.Count());
        groupedDict = byKind.Count * 100 + (byKind.ContainsKey(Kind.Gem) ? byKind[Kind.Gem] : 0);
        groupedQuery = (from i in items group i.weight by i.kind into g where g.Count() > 1 select g.Sum()).Sum();
        groupedBest = items.GroupBy(i => i.weight % 3).OrderByDescending(g => g.Count()).First().Key;
        groupedLongest = items.GroupBy(i => i.tag).MaxBy(g => g.Sum(i => i.weight)).Key.Length;
        groupedByFlag = items.GroupBy(i => i.weight > 3).Select(g => (g.Key ? 1000 : 0) + g.Count()).Sum();
        groupedRows = HashInts(items.GroupBy(i => i.kind, i => i.id).SelectMany(g => g).ToList()); // expect: PCS0916
        groupedLooped = 0;
        foreach (var g in items.GroupBy(i => i.name).OrderBy(k => k.Key))
            foreach (var i in g)
                groupedLooped = groupedLooped * 7 % 100003 + i.id + g.Key.Length;
        groupedLast = items.OrderBy(i => i.weight).GroupBy(i => i.weight % 2).Select(g => g.Last().id).Sum(); // expect: PCS0916
        groupedTop = items.GroupBy(i => i.kind).Select(g => g.OrderByDescending(i => i.weight).First().id).Sum();
        // ...read for their counts, totals, least and greatest alone, a group keeps those and no rows: of floats too,
        // of the rows that pass a test, of a value worked out for each, and where a read is under a test
        groupedKept = 0;
        foreach (var g in items.GroupBy(i => i.kind))
        {
            if (g.Count() > 2 && g.Sum(i => i.weight * 0.1f) > 0.5f)
                groupedKept += (int)(g.Sum(i => i.weight * 0.1f) * 1000f);
            groupedKept = groupedKept * 31 % 100003 + g.Min(i => i.weight) * 10 + g.Max(i => i.id - i.weight) + g.Count(i => i.weight > 3);
        }
        groupedMixed = (from i in items group i.weight * 2 - 3 by i.id % 3 into g where g.Min() < 9 orderby g.Count() descending select g.Max() * g.Sum(w => w > 0 ? w : -w)).Sum();
        // Join: each pair of rows whose keys are equal, the outer rows' order first, then the inner's
        joined = items.Join(items, a => a.weight % 3, b => b.id % 3, (a, b) => a.id * 10 + b.id).Sum();
        joinedQuery = (from a in items join n in names on a.name equals n select a.id + n.Length).Count();
        joinedBins = items.Join(bins, i => i.id % 4, b => b.Count, (i, b) => b.Count * 100 + i.id).Sum();
        // AddRange of a chain that is more than one loop, and of what groups give: no list between
        var added = new List<int>();
        added.AddRange(bins.SelectMany(b => b).Where(v => v % 2 == 1));
        added.AddRange(items.GroupBy(i => i.kind).Select(g => g.Count()));
        addedMany = HashInts(added);
        // ...of two lists joined, a loop for each, and of the joined ones that pass, or the first of them
        added.AddRange(weights.Concat(evens));
        added.AddRange(weights.Concat(evens).Where(w => w > 2).Select(w => w * 3));
        added.AddRange(weights.Concat(added.Count % 2 == 0 ? weights : evens)); // expect: PCS0916
        added.AddRange(evens.Concat(weights).Take(evens.Count + 2));
        addedJoined = HashInts(added);
        // A key that is worked out, read twice by a comparison: once each
        sortedByCalls = HashItems(items.OrderBy(i => System.Math.Abs(i.weight - 4)).ThenByDescending(i => System.Math.Min(i.weight, 5)).ThenBy(i => -i.id).ToList()); // expect: PCS0916
    }

    // ---- Rows made as they go: `new Line { id = ..., weight = ... }`, whose assignments set the new row alone ----

    static int HashLines(List<Line> values)
    {
        int h = 17;
        foreach (var l in values)
            h = (h * 31 + l.id * 100 + l.weight + l.name.Length * 7 + 1000) % 1000003;
        return h;
    }

    public int madeList, madeQuery, madeFiltered, madeLooped, madeGroups, madeJoined, madePairs, madeBeside, madeBest;

    [Simulate]
    void Made()
    {
        // A Select's rows, into a list; a query's, by its `select`; with steps after; gone through; one a group, one a
        // pair; a row in a row
        madeList = HashLines(items.Select(i => new Line { id = i.id, weight = i.weight * 2, name = i.name }).ToList()); // expect: PCS0916
        madeQuery = HashLines((from i in items where i.weight > 1 orderby i.id descending select new Line { id = i.id, weight = i.weight, name = i.tag }).ToList()); // expect: PCS0916
        madeFiltered = items.Select(i => new Line { id = i.id, weight = i.weight * 2 }).Where(l => l.weight > 4).Sum(l => l.id * 10 + l.weight);
        madeLooped = 0;
        foreach (var line in items.Select(i => new Line { id = i.id, weight = i.weight }))
            madeLooped = madeLooped * 7 % 100003 + line.id * 10 + line.weight;
        madeGroups = HashLines(items.GroupBy(i => i.kind).Select(g => new Line { id = (int)g.Key, weight = g.Sum(i => i.weight), name = g.First().name }).ToList()); // expect: PCS0916
        madeJoined = items.Join(names, i => i.name, n => n, (i, n) => new Line { id = i.id, weight = n.Length }).Sum(l => l.id * l.weight);
        madePairs = items.Select(i => new Pair { line = new Line { id = i.id, weight = i.weight }, count = i.weight + 1 }).Sum(p => p.line.id * p.count + p.line.weight);
        madeBest = items.Select(i => new Line { id = i.id, weight = i.weight }).OrderByDescending(l => l.weight).First().id;
        // A query as a field of the row made: what is set before it changes nothing it reads
        var beside = new Line { id = 3, weight = items.Count(i => i.weight > 2), name = names.Min() };
        madeBeside = beside.id * 1000 + beside.weight * 10 + beside.name.Length;
    }

    // ---- A sort in an order of the game's own ----

    public int[] ranks = new int[6];
    public int[] settled = { 5, 3, 9, 1 };
    public int byComparer, byComparerBlock, byMethod, byCreate, byDelegate, byDefault, byOrdinal, byIgnoringCase;
    public int arraySorted, arrayByLambda, arrayByComparer, arrayByMethod, fieldArraySorted, defaultFirst, defaultMax, sortedCopyFirst, keyed;
    public int tiedByComparer, tiedByLambda, settledFirst;

    // The heaviest first, the last made first of equal weights: a comparison handed by its name
    static int HeavierFirst(Item a, Item b) => a.weight != b.weight ? b.weight - a.weight : b.id - a.id;

    static int HashArray(int[] values)
    {
        int h = 17;
        foreach (var v in values)
            h = (h * 31 + v + 1000) % 1000003;
        return h;
    }

    [Simulate]
    void Orders()
    {
        // A list sorted by a comparer of the game's, by one whose Compare is statements, by a static method by its
        // name, by Comparer<T>.Create, by an anonymous method, by Comparer<T>.Default and by a StringComparer; no two
        // compare equal in any of them but the last's (OrdinalIgnoreCase's "apple" and "Apple", fewer than 17 of
        // them, which .NET sorts by insertion, keeping them in their order as the simulation's sort does)
        var sorted = new List<Item>(items);
        sorted.Sort(new ByWeightThenId());
        byComparer = HashItems(sorted);
        sorted.Sort(new ByNameThenIdDown());
        byComparerBlock = HashItems(sorted);
        sorted.Sort(HeavierFirst);
        byMethod = HashItems(sorted);
        sorted.Sort(Comparer<Item>.Create((a, b) => a.id.CompareTo(b.id)));
        byCreate = HashItems(sorted);
        sorted.Sort(delegate (Item a, Item b) { return b.id - a.id; });
        byDelegate = HashItems(sorted);
        var marks = new List<int>();
        foreach (var i in items)
            marks.Add(i.weight * 100 + i.id);
        marks.Sort(Comparer<int>.Default);
        byDefault = HashInts(marks);
        var words = new List<string>(mixed);
        words.Sort(StringComparer.Ordinal);
        byOrdinal = HashNames(words);
        words.Sort(StringComparer.OrdinalIgnoreCase);
        byIgnoringCase = HashNames(words);
        // Array.Sort: by the elements' own order, a comparison, a comparer of the game's, a method by its name; a field
        var row = new int[items.Count];
        for (int k = 0; k < row.Length; k++)
            row[k] = items[k].weight * 100 + items[k].id;
        Array.Sort(row);
        arraySorted = HashArray(row);
        Array.Sort(row, (a, b) => b.CompareTo(a));
        arrayByLambda = HashArray(row);
        var shelfRow = new Item[items.Count];
        for (int k = 0; k < shelfRow.Length; k++)
            shelfRow[k] = items[k];
        Array.Sort(shelfRow, new ByWeightThenId());
        arrayByComparer = shelfRow[0].id * 100 + shelfRow[shelfRow.Length - 1].id;
        Array.Sort(shelfRow, HeavierFirst);
        arrayByMethod = shelfRow[0].id * 100 + shelfRow[shelfRow.Length - 1].id;
        for (int k = 0; k < ranks.Length; k++)
            ranks[k] = ticks * (k + 3) % 11;
        Array.Sort(ranks);
        fieldArraySorted = HashArray(ranks);
        // Comparer<T>.Default handed to a sort step: the key's own order
        defaultFirst = items.OrderBy(i => i.weight, Comparer<int>.Default).ThenBy(i => i.id).First().id;
        defaultMax = items.MaxBy(i => i.weight * 10 + i.id, Comparer<int>.Default).id;
        // What `OrderBy(i => i, comparer)` is said to be written as: a copy sorted in it
        var copy = new List<Item>(items);
        copy.Sort(new ByWeightThenId());
        sortedCopyFirst = copy[0].id;
        // Ties: 20 rows of three weights, more than .NET sorts by insertion (16). The simulation's sort keeps equal
        // ones in the order they came, which .NET's List.Sort and Array.Sort promise nothing of: linq_more_run_test.c
        // holds these two to that order by hand, not to what C# gives
        var tied = new List<Item>();
        for (int k = 0; k < 20; k++)
            tied.Add(new Item { id = k, weight = (k * 7 + ticks) % 3 });
        var tiedRow = new Item[tied.Count];
        for (int k = 0; k < tiedRow.Length; k++)
            tiedRow[k] = tied[k];
        tied.Sort(new ByWeight());
        tiedByComparer = HashItems(tied);
        Array.Sort(tiedRow, (a, b) => a.weight - b.weight);
        tiedByLambda = 17;
        foreach (var t in tiedRow)
            tiedByLambda = (tiedByLambda * 31 + t.id + 1000) % 1000003;
        // Dictionaries made with `[key] = value`: of what other queries give, and one for each item
        var ends = new Dictionary<string, int> { ["low"] = items.Min(i => i.weight), ["high"] = items.Max(i => i.weight) };
        keyed = ends["low"] * 1000 + ends["high"] + items.Select(i => new Dictionary<int, int> { [i.id] = i.weight, [-1] = 3 }).Sum(d => d.Count + d[-1]) * 100000; // expect: PCS0918
        // What Settle sorted the tick before
        settledFirst = settled[0] * 1000 + settled[3];
    }

    // A method whose one change is the array it sorts: the system changes the Shelf
    [Simulate]
    void Settle()
    {
        Array.Sort(settled);
    }
}

// A comparer of the game's: the lightest first, the first made first of equal weights (no two compare equal)
public class ByWeightThenId : IComparer<Item>
{
    public int Compare(Item a, Item b) => a.weight != b.weight ? a.weight.CompareTo(b.weight) : a.id.CompareTo(b.id);
}

// ...one whose Compare is statements, its parameters named otherwise: by name ordinally, the last made first of
// equal names
public class ByNameThenIdDown : IComparer<Item>
{
    public int Compare(Item x, Item y)
    {
        int byName = string.CompareOrdinal(x.name, y.name);
        if (byName != 0)
            return byName;
        return y.id - x.id;
    }
}

// ...and one by weight alone, which many rows share
public class ByWeight : IComparer<Item>
{
    public int Compare(Item a, Item b) => a.weight - b.weight;
}
