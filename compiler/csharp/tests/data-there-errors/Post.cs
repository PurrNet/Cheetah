using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

[Serializable]
public class Unit
{
    public int id;
    public int hp;
}

// Objects that can be null in C# and can't here, handed to a method that tests for it
public class Post : SimulatedIdentity
{
    Unit[] slots = new Unit[4];
    Unit target;
    Unit own = new Unit();
    List<Unit> units = new List<Unit>();
    public int n;

    void Hit(Unit unit) { if (unit == null) return; unit.hp--; }

    // One of two of the name: written as they are
    void Mark(Unit unit) { if (unit == null) return; unit.id++; } // expect: PCS0535
    void Mark(int at) { Mark(units[at]); }

    [Simulate]
    void Tick()
    {
        Hit(own);
        Hit(slots[1]); // expect: PCS0535
        Hit(target); // expect: PCS0535
        foreach (var slot in slots) Hit(slot); // expect: PCS0535
        while (n < 3 && units.Count > n) { Hit(units.Find(u => u.hp > 3)); n++; }
        var found = units.Find(u => u.hp > 5);
        Mark(found);
        Mark(1);
    }
}
