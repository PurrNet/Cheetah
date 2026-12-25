// .NET's collections and text in static methods: the twin of ../identity-lists, whose schedule must be this one's.
// Written from its Depot.cs by a script (each field through `depot.`); a reference is an Entity here.

using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Lists", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public struct Unit : IComponent { public int hp; }

public struct Depot : IComponent
{
    public List<int> scores;
    public List<int> extra;
    public List<Entity> units;
    public Queue<int> orders;
    public Queue<int> burst;
    public Stack<int> undo;
    public HashSet<int> seen;
    public Dictionary<int, int> stock;
    public StringBuilder journal;
    public int ticks;
    [Default(2.5f)] public float ratio;
    public int doubledCount, removedCount, reversedFirst, reversedLast, sortedFirst, sortedLast, downFirst, indexOf, total, unitCount, again;
    public bool contains;
    public int taken, peeked, queued, queueOrder, burstSum, burstLeft, top, popped, stacked, stackOrder, laterCount, pileTop;
    public bool queueHas, queueHasNot, stackHas;
    public int seenCount, seenOrder, stockCount, got, gotDefault, keyOrder, valueOrder, chained, pairs;
    public string line, formats, built, cleared, upper, kept, joined;
    public int builtLength, blank;
}

public static class Depots
{
    [Simulate]
    static void Lists(ref Depot depot, World world)
    {
        depot.ticks += 1;
        depot.scores.Clear();
        depot.scores.AddRange(new[] { 4, -1, 0, 2 });
        depot.scores.AddRange(depot.extra);
        depot.scores.AddRange(depot.extra.Where(x => x > 2));
        depot.scores.AddRange(depot.scores);
        depot.doubledCount = depot.scores.Count;
        depot.scores.RemoveAll(s => s < 1);
        depot.removedCount = depot.scores.Count;
        depot.scores.Reverse();
        depot.reversedFirst = depot.scores[0];
        depot.reversedLast = depot.scores[depot.scores.Count - 1];
        depot.scores.Sort();
        depot.sortedFirst = depot.scores[0];
        depot.sortedLast = depot.scores[13];
        depot.scores.Sort((a, b) => b.CompareTo(a));
        depot.scores.Insert(1, 9);
        depot.scores.RemoveAt(0);
        depot.downFirst = depot.scores[0];
        depot.contains = depot.scores.Contains(9);
        depot.indexOf = depot.scores.IndexOf(4);
        var copy = new List<int>(depot.scores);
        copy.Add(7);
        var sized = new List<int>(8);
        sized.Add(copy.Count);
        depot.total = sized[0] * 100 + depot.scores.Count;
        depot.scores.TrimExcess();
        // A list of references: the test reads each through the simulation
        depot.unitCount = depot.units.Count;
        depot.units.RemoveAll(u => world.Get<Unit>(u).hp == 0); // expect: PCS0938
        if (depot.scores.Count > 20) depot.scores.RemoveAll(s => s == 0);
        // A chain that reads the list it is added to is made first: the loop would meet what it added
        depot.scores.AddRange(depot.scores.Where(s => s > 8)); // expect: PCS0916
        depot.again = depot.scores.Count;
        depot.scores.RemoveAt(depot.scores.Count - 1);
    }

    [Simulate]
    static void Lines(ref Depot depot)
    {
        depot.orders.Enqueue(depot.ticks);
        depot.orders.Enqueue(depot.ticks * 10);
        depot.taken = 0;
        if (depot.orders.Count > 2)
            depot.taken = depot.orders.Dequeue();
        depot.peeked = depot.orders.Peek();
        depot.queued = depot.orders.Count;
        depot.queueOrder = 0;
        foreach (var order in depot.orders)
            depot.queueOrder = depot.queueOrder * 3 + order;
        depot.queueHas = depot.orders.Contains(10);
        depot.queueHasNot = depot.orders.Contains(99);

        // What was depot.taken is dropped from the list once it is half of it, and an empty queue gives zero
        if (depot.ticks == 1)
        {
            for (int i = 0; i < 40; i++)
                depot.burst.Enqueue(i);
        }
        depot.burstSum += depot.burst.Dequeue() + depot.burst.Dequeue() + depot.burst.Dequeue(); // expect: PCS0918
        depot.burstLeft = depot.burst.Count;

        depot.undo.Push(depot.ticks);
        depot.undo.Push(depot.ticks + 100);
        depot.top = depot.undo.Peek();
        depot.popped = 0;
        if (depot.undo.Count > 3)
            depot.popped = depot.undo.Pop();
        depot.stacked = depot.undo.Count;
        depot.stackOrder = 0;
        foreach (var step in depot.undo)
            depot.stackOrder = depot.stackOrder * 3 + step;
        depot.stackHas = depot.undo.Contains(101);

        var later = new Queue<int>();
        later.Enqueue(5);
        later.Enqueue(6);
        later.Dequeue();
        depot.laterCount = later.Count * 10 + later.Peek();
        var pile = new Stack<int>(depot.scores);
        depot.pileTop = pile.Pop() * 100 + pile.Count;
        if (depot.ticks == 20)
        {
            depot.orders.Clear();
            depot.undo.Clear();
        }
    }

    [Simulate]
    static void Maps(ref Depot depot)
    {
        depot.seen.Clear();
        depot.seen.UnionWith(depot.scores);
        depot.seen.ExceptWith(depot.extra);
        depot.seenCount = depot.seen.Count;
        depot.seenOrder = 0;
        foreach (var number in depot.seen)
            depot.seenOrder = depot.seenOrder * 10 + number;

        depot.stock.Clear();
        depot.stock.Add(1, 5);
        depot.stock[2] = 7;
        depot.stock.TryAdd(1, 50);
        depot.stock.TryAdd(3, 9);
        depot.stockCount = depot.stock.Count;
        depot.got = depot.stock.GetValueOrDefault(2);
        depot.gotDefault = depot.stock.GetValueOrDefault(8) * 100 + depot.stock.GetValueOrDefault(9, 42);
        depot.keyOrder = 0;
        foreach (var key in depot.stock.Keys)
            depot.keyOrder = depot.keyOrder * 10 + key;
        depot.valueOrder = 0;
        foreach (var value in depot.stock.Values)
            depot.valueOrder = depot.valueOrder * 10 + value;
        depot.chained = depot.stock.Values.Sum() * 100 + depot.stock.Keys.Count(k => k > 1) * 10 + depot.stock.Count(e => e.Value > 6);
        depot.pairs = 0;
        foreach (var pair in depot.stock)
            depot.pairs += pair.Key * pair.Value;
    }

    [Simulate]
    static void Text(ref Depot depot)
    {
        depot.line = string.Format("{0} of {1:F1} ({2:D2})", depot.total, depot.ratio, depot.indexOf);
        depot.formats = depot.ratio.ToString("F2") + depot.total.ToString("D5") + depot.ratio.ToString("0.0") + depot.indexOf.ToString("00") + $"{depot.ratio:F1}/{depot.indexOf:D2}/{depot.total:X}";
        depot.formats += depot.ratio.ToString(CultureInfo.InvariantCulture) + depot.ratio.ToString("F0", CultureInfo.InvariantCulture);
        var sb = new StringBuilder();
        sb.Append("hp ").Append(depot.indexOf).Append('/').AppendLine();
        sb.AppendLine("done");
        sb.AppendFormat("{0}:{1:F2}", depot.indexOf, depot.ratio);
        depot.builtLength = sb.Length;
        depot.built = sb.ToString();
        if (sb.Length > 10)
            sb.Clear();
        sb.Append("x");
        depot.cleared = sb.ToString();
        depot.upper = depot.built.ToUpperInvariant();
        // A value with text written in it is depot.joined on, where an interpolation can't hold it
        depot.joined = string.Format("{0} is {1}{2:F1}", depot.ticks, depot.ticks > 1 ? "late " : "", depot.ratio);
        sb.Clear();
        sb.Append(depot.ticks > 1 ? "b" : "a").Append(depot.ticks).AppendLine(depot.ticks > 2 ? "!" : "?");
        depot.joined += sb.ToString();
        depot.blank = string.IsNullOrWhiteSpace(depot.cleared) ? 1 : 0;
        // A StringBuilder a field keeps is text the simulation keeps
        depot.journal.Append(depot.ticks).Append(';');
        depot.kept = depot.journal.ToString();
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var a = Spawn(new Unit { hp = 3 });
        var b = Spawn(new Unit { hp = 0 });
        var c = Spawn(new Unit { hp = 5 });
        Spawn(new Depot
        {
            extra = new List<int> { 5, 1, 3 },
            units = new List<Entity> { a, b, c },
        });
    }
}
