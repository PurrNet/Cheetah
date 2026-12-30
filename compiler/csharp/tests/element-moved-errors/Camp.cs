using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

[Serializable]
public class Unit
{
    public int id;
    public int hp;
}

// A method handed a part of an element changes the one that's in the list, so to add to the list first is an error
public class Camp : SimulatedIdentity
{
    List<Unit> units = new List<Unit>();
    List<Unit> others = new List<Unit>();
    Dictionary<int, List<int>> byKey = new Dictionary<int, List<int>>();
    int own;
    int at;

    void Hire(ref int hp) { units.Add(new Unit()); hp = 1; }

    void Fill(List<int> list) { byKey[9] = new List<int>(); list.Add(1); }

    void Fire(ref int hp) { Drop(units); hp = 1; }

    void Drop(List<Unit> all) { all.RemoveAt(0); at++; }

    // Those that have it all the while
    void Last(ref int hp) { hp = 3; units.RemoveAt(0); }

    void Beside(ref int hp) { others.Add(new Unit()); hp++; at++; }

    void Known(List<int> list) { list.Add(byKey.Count); byKey[9] = new List<int>(); }

    [Simulate]
    void Moved()
    {
        Hire(ref units[0].hp);
        Fill(byKey[2]); // expect: PCS0918
        Fire(ref units[at].hp);
        foreach (var unit in units) Hire(ref unit.hp);
        Last(ref units[1].hp);
        Beside(ref units[at].hp);
        Known(byKey[2]);
        Hire(ref own);
    }
}
