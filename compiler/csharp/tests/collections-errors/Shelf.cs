// What of .NET's collections the simulation's code refuses, each once, with what to write instead (says.expected),
// and the hints on the lines where C# throws and the simulation goes on by the language's rule. ../collections-run
// has what it takes, run tick by tick against C# itself; ../collections-coverage says it member by member.

using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Slot
{
    public int count;
    public List<int> items;
}

public class Shelf : SimulatedIdentity
{
    public List<int> xs = new List<int>();
    public List<int> ys = new List<int>();
    public Dictionary<int, int> prices = new Dictionary<int, int>();
    public HashSet<int> seen = new HashSet<int>();
    public Queue<int> orders = new Queue<int>();
    public Stack<int> undo = new Stack<int>();
    public List<Slot> slots = new List<Slot>();
    public Dictionary<int, List<int>> byKey = new Dictionary<int, List<int>>();
    public Shelf other;
    public string name = "abc";
    public int n;
    public bool b;

    // A starting value is a constant, which can't put two collections together
    static readonly int[] first = { 1, 2 };
    public List<int> more = new List<int>(first) { 3 }; // expect: PCS0143

    // .NET's other collections, and the interfaces a field could be
    public LinkedList<int> chain; // expect: PCS0300
    public SortedDictionary<int, int> byOrder; // expect: PCS0300
    public SortedSet<int> ordered; // expect: PCS0300
    public PriorityQueue<int, int> waiting; // expect: PCS0300
    public IList<int> some; // expect: PCS0300
    public IReadOnlyDictionary<int, int> lookup; // expect: PCS0300

    // A local that is one of two lists is that list itself in C#, and a copy in the simulation: a change through it,
    // or a change of the list before the local is read again
    [Simulate]
    void Chosen()
    {
        List<int> pick = n > 2 ? xs : ys; // expect: PCS0403
        pick.Add(2);
        var looked = n > 3 ? xs : ys; // expect: PCS0403
        xs.Add(1);
        n = looked.Count;
    }

    // A method that changes the list it is handed, handed one made on the line
    static void Fill(List<int> into)
    {
        into.Add(3);
    }

    [Simulate]
    void Handed()
    {
        Fill(new List<int>()); // expect: PCS0015
    }

    // A list in an element, handed to a method that changes it, is taken out, handed and put back; a struct's copy
    // handed so is put back on the next line; another entity's is changed in an Edit, as any change of it is
    [Simulate]
    void Elements()
    {
        Fill(slots[0].items); // expect: PCS0015
        Fill(byKey[2]); // expect: PCS0015 PCS0918
        var slot = slots[1];
        Fill(slot.items); // expect: PCS0401
        var kept = slots[2];
        Fill(kept.items);
        slots[2] = kept;
    }

    [Simulate]
    void Others()
    {
        Fill(other.xs); // expect: PCS0906
    }

    static List<int> Made()
    {
        return new List<int> { 1, 2 };
    }

    static void Add(int x)
    {
    }

    static bool Big(int x)
    {
        return x > 3;
    }

    // What .NET hands on of its own (comparers, enumerators, views, the room it plans, its serialization)
    [Simulate]
    void DotNets()
    {
        var copy = new HashSet<int>(EqualityComparer<int>.Default); // expect: PCS0143
        var letters = new List<char>(name); // expect: PCS0143
        xs.Sort(Comparer<int>.Default.Compare); // expect: PCS0551
        n = xs.BinarySearch(3, Comparer<int>.Default); // expect: PCS0551
        n = xs.EnsureCapacity(8); // expect: PCS0551
        n = prices.EnsureCapacity(8); // expect: PCS0551
        n = orders.EnsureCapacity(8); // expect: PCS0551
        n = xs.Capacity; // expect: PCS0551
        prices.OnDeserialization(null); // expect: PCS0551
        prices.Keys.CopyTo(new int[4], 0); // expect: PCS0551
        seen.CopyTo(new int[4]); // expect: PCS0551
        n = copy.Count + letters.Count;
    }

    // Loops with what they are handed written into them: a lambda, a collection the method keeps
    [Simulate]
    void Loops()
    {
        xs.ForEach(Add); // (read as `x => Add(x)`)
        n = xs.FindIndex(Big);
        xs.CopyTo(new int[4]); // expect: PCS0015
        xs.InsertRange(0, seen); // expect: PCS0551
        b = seen.Overlaps(orders); // expect: PCS0551
        seen.IntersectWith(Made()); // expect: PCS0551
        b = seen.SetEquals(Made());
        xs.ForEach(x =>
        {
            for (int i = 0; i < x; i++)
                if (i > 2)
                    return; // expect: PCS0551
            n += x;
        });
    }

    // A list a dictionary's TryGetValue hands out is the dictionary's own in C#, and changed through the local, the
    // dictionary changes: the simulation names `map[key]` for it where nothing makes that another place (the key
    // changes after here), and the new list the local is given is put in the dictionary (not here)
    [Simulate]
    void Grouped()
    {
        if (byKey.TryGetValue(n, out var mine)) // expect: PCS0400
            mine.Add(1);
        n++;
        if (!byKey.TryGetValue(n + 1, out List<int> made)) // expect: PCS0400
            made = new List<int>();
        made.Add(2);
    }

    // Where C# throws and the simulation goes on: a missing key, an empty queue, a key added twice, a list changed
    // while a foreach goes through it
    [Simulate]
    void Throws()
    {
        n = prices[3]; // expect: PCS0918
        n += orders.Dequeue(); // expect: PCS0918
        prices.Add(1, 2); // expect: PCS0918
        foreach (var x in xs)
            if (x > 3)
                xs.Add(1); // expect: PCS0918
    }

    // ...and not where the method asks first
    [Simulate]
    void Asks()
    {
        if (prices.ContainsKey(4))
            n = prices[4];
        if (orders.Count > 0)
            n += orders.Dequeue();
        if (!prices.ContainsKey(5))
            prices.Add(5, 1);
    }
}
