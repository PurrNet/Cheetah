using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable] public class Ware { public int id, count; }

// A name of an object that isn't the stored one any more, or may not be
[Serializable]
public class Crate
{
    public List<Ware> wares = new List<Ware>();
    public void Trim() { Drop(); }
    void Drop() { wares.RemoveAt(0); }
}

public class Shop : SimulatedIdentity
{
    List<Ware> wares = new List<Ware>(), spare = new List<Ware>();
    Dictionary<int, Ware> byId = new Dictionary<int, Ware>();
    int n;

    [Simulate]
    void Twice() { var it = new Ware(); wares.Add(it); spare.Add(it); it.count = 5; } // expect: PCS0534

    [Simulate]
    void Moved()
    {
        var it = new Ware();
        wares.Add(it);
        wares.RemoveAt(0);
        it.count = 5; // expect: PCS0536
        var at = new Ware();
        byId[n] = at;
        n++;
        at.count = 5; // expect: PCS0536
    }

    [Simulate]
    void Looped()
    {
        var it = new Ware();
        for (int i = 0; i < 3; i++) { wares.Add(it); it.count++; } // expect: PCS0534
    }

    [Simulate]
    void Maybe()
    {
        var it = new Ware();
        if (n > 2) wares.Add(it);
        it.count++; // expect: PCS0534
    }

    [Simulate]
    void Unstored()
    {
        var it = wares.Find(w => w.id == 2);
        if (it == null) it = new Ware { id = 2 }; // expect: PCS0534
        it.count++;
    }

    [Simulate]
    void Elsewhere()
    {
        var it = wares.Find(w => w.id == 2);
        if (it == null)
        {
            it = new Ware { id = 2 };
            spare.Add(it); // expect: PCS0534
        }
        it.count++;
    }

    static void Empty(List<Ware> list) { list.Clear(); }
    static void Tidy(List<Ware> list) { if (list.Count > 3) Empty(list); }

    [Simulate]
    void Helped()
    {
        var it = wares[0];
        Tidy(wares);
        it.count++; // expect: PCS0536
    }

    // By a method of the object that holds them, which another of its own does
    [Simulate]
    void Within()
    {
        var it = crate.wares[1];
        crate.Trim();
        it.count++; // expect: PCS0536
    }

    Crate crate = new Crate();
}
