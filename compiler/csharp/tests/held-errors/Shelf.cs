// A list made anew of structs that hold a list has the very lists of the ones it was made of in C#, and its own in the
// simulation: refused where code changes one, with what to write instead (says.expected). What each comes to beside C#
// itself is tests/same_answers/cases/csharp/sharing.txt.

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public struct Bag
{
    public int n;
    public List<int> items;
}

public struct Crate
{
    public int worth;
    public Crate[] Beside { set { worth = value.Length; } }
}

public class Shelf : SimulatedIdentity
{
    public List<Bag> bags = new List<Bag>();
    public List<Bag> kept = new List<Bag>();
    public Dictionary<int, Bag> byId = new Dictionary<int, Bag>();
    public List<List<int>> rows = new List<List<int>>();
    public List<List<int>> shown = new List<List<int>>();
    public List<int> counts = new List<int>();
    public List<int> last = new List<int>();
    public Crate[] crates = new Crate[3];
    public int total;

    List<Bag> Heavy() => bags.Where(b => b.n > 5).ToList(); // expect: PCS0916
    List<int> Counts() { return counts; }
    void Keep(List<Bag> all) { kept = new List<Bag>(all); }
    void Fill(List<Bag> all) { all[0].items.Add(1); }

    [Simulate]
    void Changes()
    {
        bags[0].items.Add(1);
        rows[0].Add(1);
        counts.Add(1);
    }

    [Simulate]
    void Stored()
    {
        kept = new List<Bag>(bags); // expect: PCS0401
        kept = bags.Where(b => b.n > 5).ToList(); // expect: PCS0401 PCS0916
        kept = Heavy(); // expect: PCS0401
        kept.AddRange(bags.Take(2)); // expect: PCS0401
        foreach (var bag in bags)
            kept.Add(bag); // expect: PCS0401
        byId = bags.ToDictionary(b => b.n); // expect: PCS0401
        shown = rows.ToList(); // expect: PCS0402
        last = Counts(); // expect: PCS0402
        Keep(bags); // expect: PCS0401
        crates[0].Beside = crates; // expect: PCS0402
        crates[Counts()[0]].Beside = crates; // expect: PCS0402
    }

    // By a local: a change of the place before the local's own is read, one through the local, and what runs meanwhile
    [Simulate]
    void Named()
    {
        var heavy = bags.Where(b => b.n > 5).ToList(); // expect: PCS0401 PCS0916
        bags[0].items.Add(2);
        foreach (var bag in heavy)
            total += bag.items.Count;
        var copy = new List<Bag>(bags); // expect: PCS0401
        Fill(copy);
    }

    // Not refused: nothing of the list is read after, back in its own place, taken out of the old one, each with its own
    [Simulate]
    void Taken()
    {
        var heavy = bags.OrderBy(b => b.n).ToList(); // expect: PCS0916
        bags[0].items.Add(2);
        foreach (var bag in heavy)
            total += bag.n;
        bags = bags.Where(b => b.items.Count > 0).ToList(); // expect: PCS0916
        kept.AddRange(bags);
        bags.Clear();
        kept.Clear();
        foreach (var bag in bags)
            kept.Add(new Bag { n = bag.n, items = new List<int>(bag.items) });
        total += Heavy().Count;
    }

    // A struct handed over is a copy in C#, whose list is the caller's. Not refused: given a list of its own first, handed
    // back to where it came from, and by `ref`
    static void Polish(Bag bag) { bag.items[0] = 9; } // expect: PCS0401
    static Bag With(Bag bag, int item) { bag.n++; bag.items.Add(item); return bag; }
    static int Tried(Bag bag) { bag.items = new List<int>(bag.items); bag.items.Add(1); return bag.items.Count; }
    static void Fill(ref Bag bag) { bag.items.Add(1); }

    [Simulate]
    void Handed()
    {
        var bag = new Bag { n = 1, items = new List<int> { 1 } };
        Polish(bag);
        var other = With(bag, 2); // expect: PCS0401
        bag = With(With(bag, 3), 4);
        Fill(ref bag);
        total += Tried(bag) + other.n + bag.items.Count;
    }
}
