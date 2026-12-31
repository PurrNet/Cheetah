using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// What the game's own data classes refuse: what only an object can say (PCS0535), one object in two places
// (PCS0534), a change the simulation can't place (PCS0536), and the classes that are no data (PCS0300 where one is
// held in what the simulation keeps, PCS0547 where a line reaches a field of one).
[Serializable]
public class Crate
{
    public int weight;
    public string label = "crate";
    public List<int> marks = new List<int>(); public void Put(int more) => weight += more; public void Named(string name) => label = name;

    public bool TryUnload()
    {
        if (weight == 0)
            return false;
        weight--;
        return true;
    }

    // A method of the class that changes one it is handed, which may be itself
    public void Pour(Crate into) // expect: PCS0536
    {
        into.weight += weight;
    }

    // ...and one that reads the one it is handed after changing itself
    public void Merge(Crate other)
    {
        weight += other.weight;
        label = other.label; // expect: PCS0536
    }
}

// A class that code never changes: only what an object alone can say is refused of it
[Serializable]
public class Label
{
    public int id;
    public string text = "";
}

[Serializable]
public class Pallet
{
    public Crate top = new Crate();
    public List<Crate> crates = new List<Crate>();
}

// Classes that are no data, each with its reason
public class Chained { public int value; public Chained next; }
// (A class that derives from another, or implements an interface, is one class of a closed hierarchy, kept as one
// value where the hierarchy can be: these two have what keeps theirs from being one, tests/identity-orders-errors has
// the rest, and tests/identity-orders what runs)
public abstract class Figure { public int sides; public abstract int Corners { get; } }
public class Square : Figure { public int side; public override int Corners => 4; }
public interface INamed { string Title { get; } }
public class Named : INamed { public string name; public string Title => name; }
public class Boxed<T> { public T value; }
public class Wired { public int at; public UnityEngine.Events.UnityAction done; }
public class Drawn { public int at; public Material material; }
public class Rung { public int at; public event Action rang; }
// What a constructor sets is how the value is made, and no change of it: a `Built` is copied freely (`built = builts[0]`).
// (One that only sets fields from what it is handed is a function that makes the value, tests/identity-meets: this
// one does more.)
public class Built
{
    public int size;
    public Built(int size) { if (size > 0) this.size = size; } // expect: PCS0003
}

// A class no line changes that holds one that is changed: a copy of it could be told from the thing itself
[Serializable]
public class Shelf
{
    public Crate crate = new Crate();
    public int row;
}

// A struct that holds a class that is no data says why at the field
[Serializable]
public struct Rack
{
    public int size;
    public Wired wired; // expect: PCS0300
}

public class Datas : SimulatedIdentity
{
    public List<Crate> crates = new List<Crate>(); Dictionary<string, Crate> tagged = new Dictionary<string, Crate>();
    public List<Crate> spare = new List<Crate>();
    public List<Pallet> pallets = new List<Pallet>();
    public List<Label> labels = new List<Label>();
    public Crate held = new Crate();
    public Crate other = new Crate();
    public Label shown = new Label();
    public Pallet pallet = new Pallet();
    public Datas neighbour;
    public int at;
    public int count;
    public bool flag;

    public Chained chained;
    public Square square;
    public Named named;
    public Boxed<int> boxed;
    public Wired wired;
    public Drawn drawn;
    public Rung rung;
    public Built built;
    public List<Built> builts = new List<Built>();
    public List<Shelf> shelves = new List<Shelf>();
    public Shelf shelf = new Shelf();
    // A list whose one move anywhere is an element replaced whole (Swaps)
    public List<Crate> swapped = new List<Crate>();
    public Rack rack;
    public Dictionary<Label, int> byLabel = new Dictionary<Label, int>(); // expect: PCS0300
    public HashSet<Label> seen = new HashSet<Label>(); // expect: PCS0300

    [Simulate]
    void Update()
    {
        // A field of a class that is no data is plain C#'s own: a line that reaches it is refused with why the
        // class can't be kept as a value (PCS0547, the id of what a simulated class holds in plain objects)
        count += chained.value; // expect: PCS0547
        count += square.side; // expect: PCS0547
        count += named.name.Length; // expect: PCS0547
        count += boxed.value; // expect: PCS0547
        count += wired.at; // expect: PCS0547
        count += drawn.at; // expect: PCS0547
        count += rung.at; // expect: PCS0547
        count += built.size + byLabel.Count + seen.Count + rack.size;
        if (builts.Count > 0)
            built = builts[0];
    }

    // ---- What only an object can say (PCS0535) ----

    [Simulate]
    void Objects()
    {
        shown = null; // expect: PCS0535
        if (shown == labels[0]) // expect: PCS0535
            count++;
        if (held != null) // expect: PCS0535
            count++;
        var either = shown ?? labels[0]; // expect: PCS0535
        count += either.id;
        count += shown?.id ?? 0; // expect: PCS0535
        if (shown is null) // expect: PCS0535
            count++;
        if (labels.Contains(shown)) // expect: PCS0535
            count++;
        count += labels.IndexOf(shown); // expect: PCS0535
        labels.Remove(shown); // expect: PCS0535
    }

    // ---- One object in two places (PCS0534) ----

    [Simulate]
    void Twice()
    {
        // One that is kept, kept again
        held = crates[0]; // expect: PCS0534
        spare.Add(crates[at]); // expect: PCS0534
        pallet = new Pallet { top = held }; // expect: PCS0534
        spare = new List<Crate> { other }; // expect: PCS0534
        // A list of them, kept again
        spare = crates; // expect: PCS0534
        spare.AddRange(crates); // expect: PCS0534
        spare = new List<Crate>(crates); // expect: PCS0534
        spare.InsertRange(0, crates); // expect: PCS0534
        // One of a class that only holds a changed one
        shelf = shelves[0]; // expect: PCS0534
        // One made here, used after it is stored
        var made = new Crate { weight = 2 };
        if (at > 0) crates.Add(made);
        made.weight = 3; // expect: PCS0534
        // ...stored twice
        var twin = new Crate();
        pallet = new Pallet { top = twin, crates = new List<Crate> { twin } }; // expect: PCS0534
        // ...and made once, stored each time round a loop
        var same = new Crate();
        for (int i = 0; i < 3; i++)
            crates.Add(same); // expect: PCS0534
        // A local given one of another list
        Crate named = crates[0];
        named.weight++;
        named = pallet.crates[1]; // expect: PCS0534
        var fresh = new Crate();
        fresh.weight = 1;
        fresh = new Crate(); // expect: PCS0534
        Crate late; // expect: PCS0536
        late = crates[0]; // expect: PCS0534
        if (flag) late = pallet.crates[0]; // expect: PCS0534
        late.weight++;
    }

    // ---- A change the simulation can't place (PCS0536) ----

    [Simulate]
    void Places()
    {
        // A local that is no one place
        Crate either = flag ? crates[0] : pallet.crates[0]; // expect: PCS0536
        either.weight++;
        var byName = new Dictionary<string, Crate>();
        if (flag || byName.TryGetValue("a" + Pick(), out Crate found) && found.weight++ > 3) // expect: PCS0536
            flag = !flag;
        byName.TryGetValue("b", out Crate missing); // expect: PCS0536
        if (missing != null) missing.weight++; // expect: PCS0535
        byName.GetValueOrDefault("c").weight++; // expect: PCS0536
        if (byName.TryGetValue("d", out Crate gone))
        {
            byName.Clear();
            gone.weight++; // expect: PCS0536
        }
        // A local whose place moves before it is used again
        Crate first = crates[0];
        crates.RemoveAt(1);
        first.weight++; // expect: PCS0536
        Crate best = null;
        foreach (var crate in crates)
            if (best == null || crate.weight > best.weight) best = crate;
        crates.RemoveAt(0);
        if (best != null) best.weight++; // expect: PCS0536
        Crate current = crates[at];
        crates.Insert(0, new Crate());
        current.weight++; // expect: PCS0536
        Crate reached = crates[at];
        Shuffle();
        reached.weight++; // expect: PCS0536
        Crate picked = crates[Pick()]; crates.RemoveAt(1); // expect: PCS0536
        picked.weight++;
        // ...by a line further down a loop, which runs before the next time round
        Crate looped = crates[0];
        for (int i = 0; i < 3; i++)
        {
            looped.weight++; // expect: PCS0536
            crates.RemoveAt(1);
        }
        // ...by a function handed the class itself
        Crate handed = crates[at];
        Reorder(this);
        handed.weight++; // expect: PCS0536
        // ...by a property with code, which is a call
        Crate asked = crates[at];
        count += Total;
        asked.weight++; // expect: PCS0536
        // ...and in a list whose elements are only ever replaced whole
        Crate kept = swapped[0];
        Swap();
        kept.weight++; // expect: PCS0536
        // A loop that changes what it goes through
        foreach (Crate each in byName.Values.Concat(crates)) // expect: PCS0536
            each.weight++;
        foreach (Crate each in crates)
        {
            each.weight++;
            crates.Add(new Crate()); // expect: PCS0536 PCS0918
        }
        // One nothing keeps, handed to a method that changes it
        for (; at < 0; Load(new Crate(), 2)) at++; // expect: PCS0536
    }

    [Simulate]
    void Taken()
    {
        // An element taken out of its list for the statement
        Move(crates[0], crates[1]); // expect: PCS0536
        if (flag && tagged["a"].TryUnload()) // expect: PCS0536
            count++;
        crates[Pick()].TryUnload(); // expect: PCS0536
        crates[0].label = "of " + Remade(); // expect: PCS0536
        crates[0].label = "of " + Total; // expect: PCS0536
        crates[0].Put(crates[1].weight); // expect: PCS0536
        crates[0].Named(Describe()); // expect: PCS0536
        crates[at].label = "next " + at++; // expect: PCS0536
        count += (crates[0].TryUnload() ? 1 : 0) + (spare[0].TryUnload() ? 1 : 0); // expect: PCS0536
        while (crates[0].TryUnload()) // expect: PCS0536
            count++;
        if (flag)
            count++;
        else if (crates[0].TryUnload()) // expect: PCS0536
            count--;
    }

    void Shuffle()
    {
        at = 0;
        crates.RemoveAt(0);
    }

    int Pick() => at; void Swap() { swapped[0] = new Crate(); }

    int Total { get { crates.RemoveAt(0); return at; } }

    static void Reorder(Datas datas)
    {
        datas.crates.RemoveAt(0);
    }

    [Simulate]
    void Swaps()
    {
        if (swapped.Count > 0)
            swapped[0] = new Crate();
    }

    string Describe() => "crate " + crates[0].weight; string Remade() { crates.RemoveAt(0); return "new"; }

    // ---- Methods that are handed one ----

    static void Load(Crate crate, int weight)
    {
        crate.weight += weight;
    }

    static void Move(Crate from, Crate to) // expect: PCS0536
    {
        to.weight += from.weight;
    }

    // One that changes what it is handed, and reaches the list it may be in
    void Stamp(Crate crate)
    {
        crate.label = "stamped";
        count += crates[0].weight; // expect: PCS0536
    }

    // ...and one that runs code that can
    void Count(Crate crate)
    {
        crate.weight++;
        Shuffle(); // expect: PCS0536
    }

    // One that reads what it is handed after another is changed
    int Weigh(Crate crate)
    {
        held.weight = 0;
        return crate.weight; // expect: PCS0536
    }

    // A delegate is code the method knows nothing of: it may move what a local names
    void Shake(Func<int> pick)
    {
        Crate first = crates[0];
        first.weight++;
        int rolled = pick();
        first.weight += rolled; // expect: PCS0536
    }

    // One that returns one that is kept
    Crate Heaviest()
    {
        return at > 0 ? crates[0] : spare[0]; // expect: PCS0536
    }

    List<Crate> All() => crates; // expect: PCS0536

    [Simulate]
    void Calls()
    {
        Stamp(held);
        Count(held);
        Move(held, other);
        count += Weigh(other) + Heaviest().weight + All().Count;
        other.Pour(held);
        other.Merge(held);
        Shake(() => 2);
    }

    [On<Events.Spawned>]
    IEnumerator OnSpawned(Events.Spawned e)
    {
        Crate waited = crates[at];
        waited.weight++;
        yield return new WaitForSeconds(1f);
        waited.weight++; // expect: PCS0536
    }

    // ---- Another entity's ----

    // A change through a reference is a statement of its own, through a local that names the place too
    [Simulate]
    void Theirs()
    {
        if (neighbour == null) // expect: PCS0902
            return;
        Crate theirs = neighbour.crates[0]; // expect: PCS0902
        theirs.weight++; // expect: PCS0906
        if (theirs.TryUnload()) // expect: PCS0528
            count++;
        count += neighbour.crates[1].TryUnload() ? 1 : 0; // expect: PCS0528
        // Handed to a method that changes it, inside a larger expression
        count += Raise(theirs); // expect: PCS0528
    }

    static int Raise(Crate crate)
    {
        crate.weight++;
        return crate.weight;
    }
}

// The same in the static spelling: one refusal, and no advice to copy the list, which is refused too
public struct Stock : IComponent
{
    public List<Crate> crates;
    public List<Crate> spare;
}

public static class Stocks
{
    [Simulate]
    static void Restock(ref Stock stock)
    {
        // Over two lines: a line that has a refusal says nothing else, and the statement's first has none
        stock.spare =
            stock.crates; // expect: PCS0534
    }
}
