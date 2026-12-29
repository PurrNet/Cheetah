// C# 12's collection expressions in every place one goes: a field, a local, what a method is given and gives back, a
// value set later, either side of `?:`, a cast, one in another, and with a spread. This file has no `using System.Linq;`, which a
// spread asks nothing of in C#. compiler/tests/e2e/listed_run_test.c holds every public field, tick by tick, to what
// C# itself gives for this file (listed-run.csharp.expected, which purr-cs writes by running it as plain C#).

using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Crate
{
    public int weight;
    public List<int> marks;
}

public class Shelf : SimulatedIdentity
{
    static readonly int[] Steps = [3, 1, 2];

    public int ticks;
    public int began;
    public int stepped;
    public int kept;
    public int emptied;
    public int given;
    public int gaveBack;
    public int chosen;
    public int cast;
    public int nested;
    public int switched;
    public int seenCount;
    public int priced;
    public int queued;
    public int weighed;
    public int copied;
    public int joined;
    public int between;
    public int unique;
    public int widened;
    public int spreadKeys;
    public int spreadNested;
    public int read;

    int[] none = [];
    int[] costs = [4, 5, 6];
    List<int> order = [];
    List<int> primes = [2, 3, 5,]; // (a comma after the last)
    HashSet<int> seen = [7, 7, 8];
    Dictionary<int, int> prices = [];
    Queue<int> waiting = [];
    List<Crate> crates = [];

    static int Hash(List<int> values)
    {
        int h = 17;
        foreach (var v in values)
            h = (h * 31 + v + 1000) % 1000003;
        return h;
    }

    static int Total(int[] values)
    {
        int total = 0;
        foreach (int v in values) total += v;
        return total;
    }

    static int Read(IReadOnlyList<int> values)
    {
        int total = 0;
        foreach (int v in values) total += v;
        return total * 10 + values.Count;
    }

    static List<int> Pair(int a) => [a, a + 1];

    static int[] Few(int n)
    {
        if (n % 2 == 0) return [];
        return [n, n * 2];
    }

    [Simulate]
    void Count()
    {
        ticks++;
        began = none.Length * 100 + costs.Length * 10 + primes.Count;
        stepped += Steps[ticks % Steps.Length];
    }

    [Simulate]
    void Set()
    {
        order.Add(ticks);
        kept = Hash(order);
        if (order.Count > 4) order = [];
        emptied = order.Count;
        if (ticks % 3 == 0) costs = [ticks, 1];
        else if (ticks % 3 == 1) costs = [];
        given = Total([ticks, 2, 3]) + Total([]) + Total(costs);
        read = Read([ticks, 4]) + Read([]);
        gaveBack = Hash(Pair(ticks)) + Total(Few(ticks));
    }

    [Simulate]
    void Choose()
    {
        List<int> picked = ticks % 2 == 0 ? [1, ticks] : [];
        chosen = Hash(picked);
        var made = (List<int>)[ticks, 9];
        cast = Hash(made);
        int[][] rows = [[1, 2], [ticks], []];
        nested = 0;
        foreach (var row in rows) nested = nested * 10 + row.Length + Total(row);
        int[] onlyRead = [10, 20, 30];
        nested += onlyRead[ticks % 3];
        List<int> bySwitch = (ticks % 3) switch { 0 => [ticks], 1 => [1, 2], _ => [] };
        switched = Hash(bySwitch);
        var either = ticks % 2 == 0 ? new List<int> { ticks } : new List<int>();
        either.Add(3);
        switched += Hash(either);
        foreach (int v in ticks % 2 == 0 ? new List<int> { 1, ticks } : new List<int>()) switched += v;
        foreach (int v in (ticks % 3) switch { 0 => new List<int> { ticks }, _ => new List<int>() }) switched += v * 2;
        switched += (ticks % 2 == 0 ? new int[] { 1, 2 } : new int[] { ticks }).Length;
    }

    [Simulate]
    void Keep()
    {
        seen.Add(ticks % 5);
        seenCount = seen.Count;
        if (seen.Count > 5) seen = [ticks];
        prices[ticks % 4] = ticks;
        priced = prices.Count;
        if (prices.Count == 4) prices = [];
        waiting.Enqueue(ticks);
        queued = waiting.Count * 100 + waiting.Peek();
        if (waiting.Count == 3) waiting = [];
        crates.Add(new Crate { weight = ticks, marks = [ticks, 1] });
        weighed = 0;
        foreach (var crate in crates) weighed += crate.weight * crate.marks.Count;
        if (crates.Count == 4) crates = [new Crate { weight = 50, marks = [] }];
    }

    [Simulate]
    void Spread()
    {
        List<int> copy = [..primes];
        copy.Add(ticks);
        copied = Hash(copy) + primes.Count;
        int[] both = [ // expect: PCS0916
            ..primes, // the first,
            ticks, ticks + 1, // two of its own
            ..costs
        ];
        joined = both.Length * 1000 + Total(both);
        List<int> middle = [0, ..Pair(ticks), 9, .. ticks % 2 == 0 ? primes : order, 1]; // expect: PCS0916
        between = Hash(middle);
        primes = [..primes, ticks]; // expect: PCS0916
        if (primes.Count > 6) primes = [2, 3];
        HashSet<int> once = [..primes, 2, 3, ..order];
        unique = once.Count;
        List<float> wide = [..primes, 0.5f]; // expect: PCS0916
        float sum = 0f;
        foreach (float w in wide) sum += w;
        widened = (int)(sum * 2f);
        List<int> keys = [..prices.Keys]; // expect: PCS0916
        spreadKeys = keys.Count;
        List<List<int>> lists = [[..primes, 4], []]; // expect: PCS0916
        spreadNested = Hash(lists[0]) + lists.Count;
    }
}
