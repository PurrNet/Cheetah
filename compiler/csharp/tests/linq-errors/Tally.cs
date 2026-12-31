// What of LINQ's steps and ends the simulation's code refuses, each once, with what to write instead (says.expected):
// where a step stands in a chain, what it is handed, what a set or a dictionary keeps, the lambdas an Aggregate is
// given, the ends a sort comes before, MinBy and MaxBy, Enumerable's own makers, a query's clauses and a query
// alone, and text compared for order where it is handed what the simulation can't hand on, or a culture; GroupBy, Zip,
// Except, Append, Join, GroupJoin, SelectMany over a query's rows, Cast, OfType and SequenceEqual where they are handed
// what the simulation can't keep. ../linq-run and ../linq-more have what the simulation writes, run tick by tick against C# itself; ../identity-errors
// (Chaining.cs) has more of them.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public struct Halved
{
    public int half;
    public int Whole { set { half = value / 2; } }
}

public struct Piece
{
    public int hp;
    public string name;
    public bool alive;
}

public class Tally : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public List<int> more = new List<int>();
    public List<float> reaches = new List<float>();
    public List<bool> flags = new List<bool>();
    public List<Piece> pieces = new List<Piece>();
    public HashSet<int> seen = new HashSet<int>();
    public Dictionary<int, int> prices = new Dictionary<int, int>();
    public int count, total;
    public string word = "", other = "";
    public bool ignore;
    public List<GameObject> objects = new List<GameObject>();

    int Roll()
    {
        count += 1;
        return count;
    }

    // A dictionary's entries sorted, whose loop takes them apart
    [Simulate]
    void Apart()
    {
        foreach (var (key, price) in prices.OrderByDescending(p => p.Value)) total += price; // expect: PCS0300 PCS0916
    }

    List<int> Made()
    {
        count += 1;
        return more;
    }

    static int Add(int a, int b) => a + b;
    static int Twice(int a) => a * 2;
    static int Key(int a) => a;

    [Simulate]
    void Steps()
    {
        Roll();
        Made();
        // In the order a sort gives, turned round or read for the least of another key
        total = scores.OrderBy(s => s).Reverse().First(); // expect: PCS0550
        total = scores.OrderBy(s => s % 3).MinBy(s => s); // expect: PCS0550
        // How many, worked out once before the loop
        total = scores.Take(1..3).Count(); // expect: PCS0550
        total = scores.Take(Roll()).Count();
        foreach (var s in scores.Take(Roll()))
            total += s;
        // What Distinct keeps in a set
        total = scores.Distinct(EqualityComparer<int>.Default).Count(); // expect: PCS0550
        total = reaches.Distinct().Count(); // expect: PCS0550
        // Reverse: from the end of a list, an array, a queue or a stack, with tests and values before it
        total = scores.Take(3).Reverse().First(); // expect: PCS0550
        total = scores.AsEnumerable().Reverse().Reverse().First(); // expect: PCS0550
        total = seen.Reverse().First(); // expect: PCS0550
        total = scores.ToList().AsEnumerable().Reverse().First();
        // Concat: first, of two sources the loop is written over
        total = scores.Where(s => s > 1).Concat(more).Count(); // expect: PCS0550
        total = scores.Concat(more.Where(m => m > 1)).Count(); // expect: PCS0550
        total = prices.Keys.Concat(scores).Count(); // expect: PCS0550
        int joined = scores.Concat(Made()).Count();
    }

    [Simulate]
    void Ends()
    {
        // What a set or a dictionary is keyed by
        var byPiece = pieces.ToDictionary(p => p); // expect: PCS0550
        var twoFlags = flags.ToHashSet(); // expect: PCS0550
        // A place counted from the first, and no comparer
        total = scores.Where(s => s > 1).ElementAt(^1); // expect: PCS0550
        var unique = scores.ToHashSet(EqualityComparer<int>.Default); // expect: PCS0550
        var byScore = scores.ToDictionary(s => s, EqualityComparer<int>.Default); // expect: PCS0550
        var byKey = scores.ToDictionary(Key);
        // Aggregate's lambdas, written into the loop
        total = scores.Aggregate(Add);
        total = scores.Aggregate((a, b) => { var c = a + b; return c; }); // expect: PCS0550
        total = scores.Aggregate((a, b) => a + more.Count(m => m == b));
        total = scores.Aggregate((a, b) => a + Roll());
        total = scores.Aggregate(Roll(), (a, b) => a + b);
        total = scores.Aggregate(0, (a, b) => a + b, Twice);
        // Averages of numbers
        double mean = scores.Average(s => (int?)s) ?? 0; // expect: PCS0550
        // After a sort, an end that keeps the rows by value
        var sortedSet = scores.OrderBy(s => s).ToHashSet(); // expect: PCS0550
        // The best row's ties are broken by numbers, enums and text, and a sort's comparer is the simulation's order
        var best = pieces.OrderBy(p => p.hp).ThenBy(p => p.alive).First(); // expect: PCS0550
        var byHp = pieces.OrderBy(p => p.hp, Comparer<int>.Create((a, b) => b - a)).ToList(); // expect: PCS0550
        // MinBy and MaxBy compare numbers, enums and text, in the simulation's order
        total = scores.MinBy(s => s > 2); // expect: PCS0550
        total = scores.MaxBy(s => s, Comparer<int>.Create((a, b) => b - a)); // expect: PCS0550
    }

    [Simulate]
    void Orders()
    {
        // Text in order: ordinal, told how by a constant, of whole texts
        total = string.Compare(word, other, ignore); // expect: PCS0200
        total = string.Compare(word, 1, other, 1, 3); // expect: PCS0200
        total = string.Compare(word, other, CultureInfo.InvariantCulture, CompareOptions.None); // expect: PCS0200
        total = word.CompareTo((object)other); // expect: PCS0200
        // A culture named is the ordinal order all the same, said where it is named
        total = string.Compare(word, other, StringComparison.CurrentCulture); // expect: PCS0941
        word = pieces.OrderBy(p => p.name, StringComparer.InvariantCultureIgnoreCase).First().name; // expect: PCS0941
    }

    [Simulate]
    void Made2()
    {
        // Enumerable's own makers
        foreach (var n in Enumerable.Repeat(1, 3)) // expect: PCS0550
            total += n;
        total = Enumerable.Empty<int>().Count(); // expect: PCS0550
        // A query is its calls: a clause is the step it is, whose expression is written into the loop
        foreach (var n in from s in scores from m in more orderby m select s + m) // expect: PCS0550
            total += n;
        foreach (var s in from s in scores where more.Any(m => m == s) select s)
            total += s;
        foreach (var s in from s in scores let r = Roll() select s + r)
            total += s;
        var asked = from s in scores where s > 2 select s; // expect: PCS0102
    }

    [Simulate]
    void Spread()
    {
        // GroupBy: a key and the rows, each group read where it is gone through
        total = scores.GroupBy(s => s % 3, (k, g) => k).Count(); // expect: PCS0550
        total = scores.GroupBy(s => s, EqualityComparer<int>.Default).Count(); // expect: PCS0550
        var groups = scores.GroupBy(s => s % 3).ToList(); // expect: PCS0550
        total = scores.GroupBy(s => s % 3).First().Count(); // expect: PCS0550
        var bySum = scores.GroupBy(s => s % 3).OrderBy(g => g.Sum()).Select(g => g.Key).ToList(); // expect: PCS0550
        total = scores.GroupBy(s => s % 3).Distinct().Count(); // expect: PCS0550
        // Zip, Except, Append and the rest: what each is handed, and one that runs once to a chain
        total = scores.Zip(more, reaches).Count(); // expect: PCS0550
        total = scores.Zip(seen, (a, b) => a + b).Sum(); // expect: PCS0550
        total = scores.Except(more.Where(m => m > 2)).Count(); // expect: PCS0550
        total = scores.Append(1).Prepend(2).Count(); // expect: PCS0550
        total = scores.Join(more, s => s, m => m, (s, m) => s + m, EqualityComparer<int>.Default).Sum(); // expect: PCS0550
        total = scores.GroupJoin(more, s => s, m => m, (s, ms) => ms.Count()).Sum(); // expect: PCS0550
        total = FindAll<Tally>().SelectMany(t => t.scores, (t, s) => s).Count(); // expect: PCS0550
        // Cast and OfType: the one type a list holds
        total = scores.Cast<long>().Count(); // expect: PCS0550
        total = objects.OfType<Tally>().Count(); // expect: PCS0550
        // SequenceEqual compares by value
        count = scores.SequenceEqual(more, EqualityComparer<int>.Default) ? 1 : 0; // expect: PCS0550
    }

    public int[] keys = new int[3];
    public Piece[] row = new Piece[3];
    [Length(3)] public int[] lanes;

    int Weigh(Piece a, Piece b) => a.hp - b.hp;
    List<Piece> Pieces() => pieces;

    [Simulate]
    void Sorts()
    {
        // A sort's order where the simulation can't write it into the sort: kept in a local, a method of an object,
        // .NET's own, a comparer of the game's that keeps something, is made from something, comes from another class,
        // reaches more of itself or declares a name the method has; a part of a list, two arrays, an array of a fixed
        // length, one made on the line, a list worked out on the line, elements with no order of their own; and a sort
        // step handed a comparer of the game's
        Comparison<Piece> by = (a, b) => a.hp.CompareTo(b.hp);
        pieces.Sort(by); // expect: PCS0551
        pieces.Sort(Weigh); // expect: PCS0551
        pieces.Sort(Comparer<Piece>.Default); // expect: PCS0551
        pieces.Sort(new Within()); // expect: PCS0551
        pieces.Sort(new Made(2)); // expect: PCS0551
        pieces.Sort(new Derived()); // expect: PCS0551
        pieces.Sort(new Reaching()); // expect: PCS0551
        pieces.Sort(new Clashing()); // expect: PCS0551
        pieces.Sort(0, 2, new ByHp()); // expect: PCS0551
        Array.Sort(keys, row); // expect: PCS0551
        Array.Sort(lanes); // expect: PCS0551
        Array.Sort(new[] { 3, 1, 2 }); // expect: PCS0015
        Pieces().Sort(new ByHp()); // expect: PCS0551
        Array.Sort(row); // expect: PCS0551
        total = pieces.OrderBy(p => p, new ByHp()).First().hp; // expect: PCS0550
        // A sort by a roll is a shuffle
        total = pieces.Where(p => p.alive).OrderBy(p => UnityEngine.Random.value).First().hp; // expect: PCS0550
        total = scores.Select(s => new Halved { Whole = s }).Sum(h => h.half);
        // A lambda that changes something, taken where every element goes through in turn and in no other query, as .NET
        // leaves some of them out or runs them all first there
        total = scores.Where(s => s > Roll()).Select(s => s + Roll()).Take(3).Sum();
        total = scores.Select(s => s + Roll()).Last(); // expect: PCS0550
        total = scores.Distinct().Aggregate((a, b) => a + Roll()); // expect: PCS0550
        total = (from s in scores let r = Roll() select s + r).Last(); // expect: PCS0550
        // ...and in none that goes through what it changes, by that list's own name or another. Another list is fine
        total = scores.Select(s => Grown(s)).Sum(); // expect: PCS0550
        total = seen.Where(s => Emptied(s)).Count(); // expect: PCS0550
        if (scores.Exists(s => Grown(s) > 3)) total += 1; // expect: PCS0550
        var near = more;
        total = near.Sum(s => Kept(s)); // expect: PCS0550
        total = scores.Sum(s => Kept(s));
        total = scores.ToList().Sum(s => Grown(s));
        scores.RemoveAll(s => Grown(s) > 3); // expect: PCS0550
        seen.RemoveWhere(s => Emptied(s)); // expect: PCS0550
        // ...and one that only reads it, or hands it to code that only reads it, changes nothing
        total = scores.Sum(s => Above(scores, s)) + scores.Where(s => Above(scores, s) > 1).Count() + seen.Count(s => Held(seen, s));
        if (scores.Exists(s => Above(scores, s) > 3 && scores.Contains(s + 1))) total += 1;
        scores.ForEach(s => total += Above(scores, s));
        var found = new List<int>();
        scores.ForEach(s => found.Add(s));
        // A comparison .NET runs as often as its sort likes
        scores.Sort((a, b) => a - b + Roll()); // expect: PCS0550
        System.Array.Sort(lines, (a, b) => { total += 1; return a - b; }); // expect: PCS0550
        scores.Sort((a, b) => { int by = a % 3 - b % 3; if (by == 0) by = a - b; return by; });
    }

    public int[] lines = new int[0];

    static int Above(List<int> all, int s)
    {
        int above = 0;
        foreach (int one in all) if (one > s) above++;
        return above;
    }

    static bool Held(HashSet<int> all, int s) => all.Contains(s + 1);

    int Grown(int s)
    {
        scores.Add(s);
        return s;
    }

    int Kept(int s)
    {
        more.Add(s);
        return s;
    }

    bool Emptied(int s)
    {
        seen = new HashSet<int>();
        return s > 1;
    }
}

public class ByHp : IComparer<Piece>
{
    public int Compare(Piece a, Piece b) => a.hp.CompareTo(b.hp);
}

public class Within : IComparer<Piece>
{
    public int bias;
    public int Compare(Piece a, Piece b) => (a.hp + bias).CompareTo(b.hp);
}

public class Made : IComparer<Piece>
{
    public Made(int unused) { }
    public int Compare(Piece a, Piece b) => a.hp - b.hp;
}

public class Derived : ByHp, IComparer<Piece>
{
    public new int Compare(Piece a, Piece b) => b.hp - a.hp;
}

public class Clashing : IComparer<Piece>
{
    public int Compare(Piece a, Piece b)
    {
        int by = a.hp - b.hp;
        return by;
    }
}

public class Reaching : IComparer<Piece>
{
    int Weight(Piece p) => p.hp;
    public int Compare(Piece a, Piece b) => Weight(a) - Weight(b);
}
