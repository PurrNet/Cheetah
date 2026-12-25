using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Pot
{
    public int id;
    public int fill;
}

public class Shelf : SimulatedIdentity
{
    List<Pot> pots = new List<Pot>();
    List<Pot> spare = new List<Pot>();
    Dictionary<int, Pot> byId = new Dictionary<int, Pot>();
    int at;

    // The element of one of two lists
    Pot Either(int id) => id > 0 ? pots.Find(p => p.id == id) : spare.Find(p => p.id == id); // expect: PCS0536

    // The list changes before the element is given back
    Pot First()
    {
        var first = pots[0];
        pots.RemoveAt(0);
        return first;
    }

    [Simulate]
    void Asked()
    {
        var either = Either(at);
        if (either != null) either.fill++; // expect: PCS0535
        First().fill++; // expect: PCS0536
    }

    [Simulate]
    void Moved()
    {
        var found = pots.Find(p => p.id == at);
        if (found == null) return;
        pots.RemoveAt(0);
        found.fill++; // expect: PCS0536
    }

    [Simulate]
    void Sorted()
    {
        var low = byId.Values.OrderBy(p => p.fill).FirstOrDefault();
        if (low != null) low.fill++; // expect: PCS0535
    }
}
