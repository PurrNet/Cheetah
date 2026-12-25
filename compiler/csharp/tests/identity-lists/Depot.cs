using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using PurrNet.Cheetah;
using UnityEngine;

// .NET's collections and text past what the simulation's lists, maps, sets and text have under the same names:
// a list's AddRange, RemoveAll, Reverse and Sort, a
// Queue and a Stack, a set's UnionWith and ExceptWith, a dictionary's TryAdd, GetValueOrDefault, Keys and Values,
// string.Format, a number's format and a StringBuilder.
public class Depot : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public List<int> extra = new List<int>(16);
    public List<Unit> units = new List<Unit>();
    public Queue<int> orders = new Queue<int>();
    public Queue<int> burst = new Queue<int>(64);
    public Stack<int> undo = new Stack<int>();
    public HashSet<int> seen = new HashSet<int>();
    public Dictionary<int, int> stock = new Dictionary<int, int>();
    public StringBuilder journal = new StringBuilder();
    public int ticks;
    public float ratio = 2.5f;
    // Lists
    public int doubledCount, removedCount, reversedFirst, reversedLast, sortedFirst, sortedLast, downFirst, indexOf, total, unitCount, again;
    public bool contains;
    // A queue and a stack
    public int taken, peeked, queued, queueOrder, burstSum, burstLeft, top, popped, stacked, stackOrder, laterCount, pileTop;
    public bool queueHas, queueHasNot, stackHas;
    // A set and a dictionary
    public int seenCount, seenOrder, stockCount, got, gotDefault, keyOrder, valueOrder, chained, pairs;
    // Text
    public string line = "", formats = "", built = "", cleared = "", upper = "", kept = "", joined = "";
    public int builtLength, blank;

    [Simulate]
    void Lists()
    {
        ticks += 1;
        scores.Clear();
        scores.AddRange(new[] { 4, -1, 0, 2 });
        scores.AddRange(extra);
        scores.AddRange(extra.Where(x => x > 2));
        scores.AddRange(scores);
        doubledCount = scores.Count;
        scores.RemoveAll(s => s < 1);
        removedCount = scores.Count;
        scores.Reverse();
        reversedFirst = scores[0];
        reversedLast = scores[scores.Count - 1];
        scores.Sort();
        sortedFirst = scores[0];
        sortedLast = scores[13];
        scores.Sort((a, b) => b.CompareTo(a));
        scores.Insert(1, 9);
        scores.RemoveAt(0);
        downFirst = scores[0];
        contains = scores.Contains(9);
        indexOf = scores.IndexOf(4);
        var copy = new List<int>(scores);
        copy.Add(7);
        var sized = new List<int>(8);
        sized.Add(copy.Count);
        total = sized[0] * 100 + scores.Count;
        scores.TrimExcess();
        // A list of references: the test reads each through the simulation
        unitCount = units.Count;
        units.RemoveAll(u => u.hp == 0); // expect: PCS0938
        if (scores.Count > 20) scores.RemoveAll(s => s == 0);
        // A chain that reads the list it is added to is made first: the loop would meet what it added
        scores.AddRange(scores.Where(s => s > 8)); // expect: PCS0916
        again = scores.Count;
        scores.RemoveAt(scores.Count - 1);
    }

    [Simulate]
    void Lines()
    {
        orders.Enqueue(ticks);
        orders.Enqueue(ticks * 10);
        taken = 0;
        if (orders.Count > 2)
            taken = orders.Dequeue();
        peeked = orders.Peek();
        queued = orders.Count;
        queueOrder = 0;
        foreach (var order in orders)
            queueOrder = queueOrder * 3 + order;
        queueHas = orders.Contains(10);
        queueHasNot = orders.Contains(99);

        // What was taken is dropped from the list once it is half of it, and an empty queue gives zero
        if (ticks == 1)
        {
            for (int i = 0; i < 40; i++)
                burst.Enqueue(i);
        }
        burstSum += burst.Dequeue() + burst.Dequeue() + burst.Dequeue(); // expect: PCS0918
        burstLeft = burst.Count;

        undo.Push(ticks);
        undo.Push(ticks + 100);
        top = undo.Peek();
        popped = 0;
        if (undo.Count > 3)
            popped = undo.Pop();
        stacked = undo.Count;
        stackOrder = 0;
        foreach (var step in undo)
            stackOrder = stackOrder * 3 + step;
        stackHas = undo.Contains(101);

        var later = new Queue<int>();
        later.Enqueue(5);
        later.Enqueue(6);
        later.Dequeue();
        laterCount = later.Count * 10 + later.Peek();
        var pile = new Stack<int>(scores);
        pileTop = pile.Pop() * 100 + pile.Count;
        if (ticks == 20)
        {
            orders.Clear();
            undo.Clear();
        }
    }

    [Simulate]
    void Maps()
    {
        seen.Clear();
        seen.UnionWith(scores);
        seen.ExceptWith(extra);
        seenCount = seen.Count;
        seenOrder = 0;
        foreach (var number in seen)
            seenOrder = seenOrder * 10 + number;

        stock.Clear();
        stock.Add(1, 5);
        stock[2] = 7;
        stock.TryAdd(1, 50);
        stock.TryAdd(3, 9);
        stockCount = stock.Count;
        got = stock.GetValueOrDefault(2);
        gotDefault = stock.GetValueOrDefault(8) * 100 + stock.GetValueOrDefault(9, 42);
        keyOrder = 0;
        foreach (var key in stock.Keys)
            keyOrder = keyOrder * 10 + key;
        valueOrder = 0;
        foreach (var value in stock.Values)
            valueOrder = valueOrder * 10 + value;
        chained = stock.Values.Sum() * 100 + stock.Keys.Count(k => k > 1) * 10 + stock.Count(e => e.Value > 6);
        pairs = 0;
        foreach (var pair in stock)
            pairs += pair.Key * pair.Value;
    }

    [Simulate]
    void Text()
    {
        line = string.Format("{0} of {1:F1} ({2:D2})", total, ratio, indexOf);
        formats = ratio.ToString("F2") + total.ToString("D5") + ratio.ToString("0.0") + indexOf.ToString("00") + $"{ratio:F1}/{indexOf:D2}/{total:X}";
        formats += ratio.ToString(CultureInfo.InvariantCulture) + ratio.ToString("F0", CultureInfo.InvariantCulture);
        var sb = new StringBuilder();
        sb.Append("hp ").Append(indexOf).Append('/').AppendLine();
        sb.AppendLine("done");
        sb.AppendFormat("{0}:{1:F2}", indexOf, ratio);
        builtLength = sb.Length;
        built = sb.ToString();
        if (sb.Length > 10)
            sb.Clear();
        sb.Append("x");
        cleared = sb.ToString();
        upper = built.ToUpperInvariant();
        // A value with text written in it is joined on, where an interpolation can't hold it
        joined = string.Format("{0} is {1}{2:F1}", ticks, ticks > 1 ? "late " : "", ratio);
        sb.Clear();
        sb.Append(ticks > 1 ? "b" : "a").Append(ticks).AppendLine(ticks > 2 ? "!" : "?");
        joined += sb.ToString();
        blank = string.IsNullOrWhiteSpace(cleared) ? 1 : 0;
        // A StringBuilder a field keeps is text the simulation keeps
        journal.Append(ticks).Append(';');
        kept = journal.ToString();
    }
}
