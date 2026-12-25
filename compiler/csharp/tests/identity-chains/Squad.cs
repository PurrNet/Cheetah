using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// LINQ over a list, over a list of references and over the rows FindAll<T>() finds:
// each chain is one loop, written before the line that reads its result or as the
// `foreach` that goes through it, and a list is made only where the code asks for one.
public class Squad : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public List<Unit> units = new List<Unit>();
    public List<Unit> sorted = new List<Unit>();
    public List<int> ranked = new List<int>();
    public Unit sortedFirst, sortedLast;
    public int ticks;
    public bool ready;

    // Counts and totals
    public int alive, total, doubled, hpSum, evens, tripled, unitCount, team0, direct;
    public float reaches;
    // Searches
    public bool anyStrong, allAlive, has, hasDouble, hasNone, negative;
    public Unit firstHurt, lastAlive, weakest, strongest, lastStrong;
    public float nearestReach;
    public int firstScore, lastScore, tieFirst, tieLast, tieDown, tieDownLast, far, farLast;
    // Least and greatest
    public int least, most;
    public float reach, nearest;
    public long big;
    public double wide;
    // Loops and lists
    public int best, strongCount, strongSum, order, copyCount, arrayLength, rankedFirst, hits;
    // Under a test
    public int guarded, picked, either, within;
    // Through a method
    public int above, over;
    // A list's own searches
    public int found, foundLast, index, noIndex, bigs;
    public bool exists, every;
    public Unit hurt;

    [Simulate]
    void Count()
    {
        ticks += 1;
        ready = ticks > 1;
        alive = units.Count(u => u.hp > 0); // expect: PCS0938
        total = scores.Sum();
        doubled = scores.Sum(s => s * 2);
        hpSum = units.Select(u => u.hp).Sum();
        int even = scores.Count(s => s % 2 == 0);
        evens = even;
        tripled = scores.Select(s => s * 3).Where(t => t > 10).Count();
        unitCount = FindAll<Unit>().Count();
        team0 = FindAll<Unit>().Count(u => u.team == 0);
        // What a list says of itself is no loop
        direct = scores.Count() + scores.First() + scores.Last() + (scores.Any() ? 100 : 0);
        // A float total keeps its order
        reaches = FindAll<Unit>().Sum(u => u.reach);
    }

    [Simulate]
    void Search()
    {
        anyStrong = FindAll<Unit>().Any(u => u.hp > 7);
        allAlive = FindAll<Unit>().All(u => u.hp > 0);
        firstHurt = units.FirstOrDefault(u => u.hp < 5); // expect: PCS0938
        lastAlive = units.LastOrDefault(u => u.hp > 0);
        firstScore = scores.First(s => s > 4);
        lastScore = scores.Where(s => s < 7).Last();
        has = scores.Contains(7) || scores.Select(s => s * 2).Contains(8);
        hasDouble = scores.Select(s => s * 2).Contains(8);
        hasNone = scores.Select(s => s * 2).Contains(5);
        if (scores.Any(s => s < 0))
            negative = true;
        // The first of a sorted chain is its best row: no list, no sort
        weakest = FindAll<Unit>().Where(u => u.hp > 0).OrderBy(u => u.hp).FirstOrDefault();
        strongest = FindAll<Unit>().OrderByDescending(u => u.hp).First();
        lastStrong = FindAll<Unit>().OrderBy(u => u.hp).Last();
        nearestReach = FindAll<Unit>().OrderBy(u => u.reach).Select(u => u.reach).First();
        // Of equal keys the first is the one that came first, and the last the one that came last
        tieFirst = scores.OrderBy(s => s / 4).First();
        tieLast = scores.OrderBy(s => s / 4).Last();
        tieDown = scores.OrderByDescending(s => s / 4).First();
        tieDownLast = scores.OrderByDescending(s => s / 4).Last();
        // ...also where every key is the greatest there is
        far = scores.OrderBy(s => Mathf.Infinity).First();
        farLast = scores.OrderByDescending(s => int.MinValue).Last();
    }

    [Simulate]
    void Extremes()
    {
        least = scores.Where(s => s > 0).Min();
        most = scores.Max();
        reach = FindAll<Unit>().Max(u => u.reach);
        nearest = FindAll<Unit>().Min(u => u.reach);
        big = scores.Select(s => (long)s * 1000000000).Max();
        wide = scores.Select(s => s * 0.5).Min();
    }

    [Simulate]
    void Lists()
    {
        best = 0;
        foreach (var s in scores.Where(s => s > 2))
            best += s;
        var strong = FindAll<Unit>().Where(u => u.hp > 5).Select(u => u.hp).ToList(); // expect: PCS0916
        strongCount = strong.Count;
        strongSum = strong[0] + strong[1] + strong[2];
        sorted = units.OrderByDescending(u => u.hp).ToList(); // expect: PCS0916
        sortedFirst = sorted[0];
        sortedLast = sorted[2];
        ranked = scores.OrderBy(s => s).ToList(); // expect: PCS0916
        rankedFirst = ranked[0];
        order = 0;
        foreach (var unit in FindAll<Unit>().OrderBy(u => u.reach)) // expect: PCS0916
            order = order * 10 + unit.hp;
        var copy = scores.ToList();
        copy.Add(1);
        copyCount = copy.Count * 10 + scores.Count;
        var array = scores.Where(s => s > 1).ToArray(); // expect: PCS0916
        arrayLength = array.Length;
        // A list the loop's body changes what the chain reads of
        hits = 0;
        foreach (var s in scores.Where(s => s > 6).ToList()) // expect: PCS0916
        {
            scores.Add(s);
            hits += 1;
        }
        scores.RemoveAt(scores.Count - 1);
        scores.RemoveAt(scores.Count - 1);
    }

    // A loop over a chain that changes the rows it finds: through the World, as a loop over FindAll<T>() does
    [Simulate]
    void Mark()
    {
        foreach (var unit in FindAll<Unit>().Where(u => u.hp == 0)) // expect: PCS0907
            unit.marked = true;
    }

    [Simulate]
    void Guarded()
    {
        // The loop runs only when what stands before it lets it, as C# runs it
        if (ready && scores.Any(s => s > 6))
            guarded += 1;
        picked = ready ? scores.Count(s => s > 3) : -1;
        either = !ready || scores.All(s => s > 0) ? 1 : 0;
        within = ready && scores.All(s => s > -5) ? 2 : 1;
        above = Above(3);
        over = Over(3);
    }

    int Above(int floor) => scores.Count(s => s > floor);

    int Over(int floor)
    {
        return scores.Where(s => s > floor).Sum();
    }

    [Simulate]
    void Finds()
    {
        found = scores.Find(s => s > 4);
        foundLast = scores.FindLast(s => s < 5);
        index = scores.FindIndex(s => s == 2);
        noIndex = scores.FindIndex(s => s == 99);
        exists = scores.Exists(s => s > 6);
        every = scores.TrueForAll(s => s > -2);
        var all = scores.FindAll(s => s > 3); // expect: PCS0916
        bigs = all.Count;
        hurt = units.Find(u => u.hp == 0); // expect: PCS0938
    }
}
